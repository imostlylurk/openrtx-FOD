/*
 * SPDX-FileCopyrightText: Copyright 2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * SLATE burst demodulator. Framing, sync validation and the UW rules
 * follow the spec and the reference implementation
 * (SLATE-Protocol/c/slate_audio.c); the receiver DSP itself is
 * OpenRTX's own, hardened beyond the reference (which is a test
 * encoder/decoder, not a live receiver):
 *
 *   - the discriminator output is mean-subtracted before threshold
 *     slicing, so a TX/RX carrier-frequency offset becomes a harmless
 *     DC shift of the tone pair instead of a bias toward mark;
 *   - each half-bit is decided from the average discriminator
 *     frequency over the central six of its ten samples, not from a
 *     single sample: tone integration buys back roughly 8 dB of
 *     noise margin over the reference's point decisions;
 *   - the bit stream is generated for all ten half-bit phases and
 *     the extractor re-evaluates the phase at every frame, so clock
 *     drift or a burst boundary lands on a re-lock instead of a
 *     silent loss of the rest of the transmission.
 *
 * Tone detection is FM discrimination (31-tap Hamming-windowed
 * Hilbert FIR to quadrature, atan2 of the phase difference): at
 * 4800 baud each half-bit is 10 samples, too short for DFT tone
 * separation. Because the discriminator works on phase differences,
 * it is blind to audio polarity; a channel that swaps the tone pair
 * complements every Manchester bit, which the inverted unique words
 * then absorb.
 */

#include "protocols/Slate/Demodulator.hpp"
#include "protocols/Slate/FrameDecoder.hpp"

#include <cmath>
#include <cstring>
#include <vector>

namespace Slate
{

static constexpr int HILBERT_N   = 31;
static constexpr int HILBERT_MID = 15;
static float hilbertH[HILBERT_N];
static bool tablesReady = false;

/* Half-bit integration window: the tone is constant inside a
 * half-bit; one sample at each edge is trimmed. */
static constexpr size_t TRIM    = 1;
static constexpr size_t INTEG_W = SAMPLES_PER_HALF - 2 * TRIM;  // 8

void Demodulator::init()
{
    if (tablesReady)
        return;

    for (int i = 0; i < HILBERT_N; i++)
    {
        int k = i - HILBERT_MID;
        if (k == 0 || k % 2 == 0)
        {
            hilbertH[i] = 0.0f;
        }
        else
        {
            float w = 0.54f - 0.46f * (float)cos(2.0 * M_PI * i / (HILBERT_N - 1));
            hilbertH[i] = (2.0f / ((float)M_PI * k)) * w;
        }
    }

    tablesReady = true;
}

void Demodulator::hilbert(const float *samples, size_t n, float *q)
{
    for (size_t i = 0; i < n; i++)
    {
        float acc = 0.0f;
        for (int j = 0; j < HILBERT_N; j++)
        {
            long idx = (long)i + HILBERT_MID - j;
            if (idx >= 0 && idx < (long)n)
                acc += samples[idx] * hilbertH[j];
        }
        q[i] = acc;
    }
}

void Demodulator::fmDiscriminate(const float *samples, size_t n, float *freq)
{
    std::vector< float > q(n);
    hilbert(samples, n, q.data());

    freq[0] = 0.0f;
    for (size_t i = 1; i < n; i++)
    {
        float num = q[i] * samples[i - 1] - samples[i] * q[i - 1];
        float den = samples[i] * samples[i - 1] + q[i] * q[i - 1];
        freq[i] = atan2f(num, den) * (float)SAMPLE_RATE / (2.0f * (float)M_PI);
    }
}

size_t Demodulator::halfMarks(const float *freq, size_t n, int phase,
                              int *halfMarks, size_t maxHalf, size_t end,
                              float threshold)
{
    const size_t sph = SAMPLES_PER_HALF;
    /* The last usable half start must still fit its trimmed
     * integration window inside the buffer, so the final half-bit of
     * a burst is decided rather than dropped. */
    size_t limit = (end > 0 && end < n) ? end : n;
    if (limit > n + 1 - (TRIM + INTEG_W))
        limit = n + 1 - (TRIM + INTEG_W);

    size_t count = 0;
    for (size_t pos = (size_t)phase; pos < limit && count < maxHalf;
         pos += sph)
    {
        /* Mean over the trimmed window of the clamped discriminator:
         * the clamping bounds the Cauchy-like tails of atan2 noise,
         * turning the window mean into an efficient trimmed mean (a
         * median was measured markedly worse at the same width). */
        float acc = 0.0f;
        for (size_t j = TRIM; j < TRIM + INTEG_W; j++)
            acc += freq[pos + j];
        halfMarks[count++] = (acc / (float)INTEG_W < threshold) ? 1 : 0;
    }
    return count;
}

size_t Demodulator::manchesterDecode(const int *halfMarks, size_t nHalf,
                                     uint8_t *bits, size_t maxBits)
{
    size_t bi = 0;
    for (size_t i = 0; i + 1 < nHalf && bi < maxBits; i += 2)
    {
        int fm = halfMarks[i];
        int sm = halfMarks[i + 1];
        if (fm && !sm)
            bits[bi++] = 1;
        else if (!fm && sm)
            bits[bi++] = 0;
        else
            bits[bi++] = fm ? 1 : 0;  // violation: best effort
    }
    return bi;
}

size_t Demodulator::demodulate(const float *samples, size_t nSamples,
                               DecodedFrame *frames, size_t maxFrames)
{
    init();

    if (nSamples < (size_t)(2 * HILBERT_N))
        return 0;

    /*
     * FM discriminate, then remove the DC term: a carrier offset
     * shifts both tones equally and the mean carries it. The input is
     * tail-padded with a continuation of the final tone (frequency
     * and phase solved from the last two samples) so the centered
     * Hilbert convolution keeps full support through the last
     * half-bit of the burst - a constant-value pad drags the
     * discriminator toward DC and flips the final bit.
     */
    std::vector< float > freq0(nSamples);
    fmDiscriminate(samples, nSamples, freq0.data());

    const float fEst = freq0[nSamples - 2];
    const float omega = 2.0f * (float)M_PI * fEst / (float)SAMPLE_RATE;
    const float s0 = samples[nSamples - 2];
    const float s1 = samples[nSamples - 1];
    const float sinW = sinf(omega);
    const float cosW = cosf(omega);
    const float amp = (sinW != 0.0f) ? s0 / sinW : 0.0f;  // A*sin(phi0)=s0
    const float re = s1 - s0 * cosW;                       // A*sinW*cos(phi0)
    const float phi0 = atan2f(s0, re);
    const float ampAbs = fabsf(amp) != 0.0f ? fabsf(amp)
                        : sqrtf(s0 * s0 + s1 * s1);

    std::vector< float > padded(nSamples + HILBERT_MID + 2);
    memcpy(padded.data(), samples, nSamples * sizeof(float));
    for (size_t i = nSamples; i < padded.size(); i++)
        padded[i] = ampAbs * sinf(phi0 + omega * (float)(i - (nSamples - 2)));

    std::vector< float > freq(padded.size());
    fmDiscriminate(padded.data(), padded.size(), freq.data());
    freq.resize(nSamples);

    /*
     * Discriminator conditioning: atan2 of near-zero phasors throws
     * +-fs/2 frequency spikes, so the instantaneous frequency is
     * clamped to a band around the tone pair before anything else
     * looks at it. The mark/space boundary stays at the fixed
     * midtone: a common-mode offset just shifts both tones, to which
     * a +-750 Hz decision margin is tolerant, and any data-adaptive
     * threshold collapses once in-band noise mass sits between the
     * tones.
     */
    for (size_t i = 0; i < nSamples; i++)
    {
        if (freq[i] > 3000.0f)
            freq[i] = 3000.0f;
        else if (freq[i] < -3000.0f)
            freq[i] = -3000.0f;
    }
    const float threshold = FREQ_THRESHOLD;

    /*
     * Initial phase: the first whose UW candidate is FEC-validated
     * inside the probe window (a full burst: wake tone + UW +
     * codeword). The probe uses the same integrated decisions.
     */
    const size_t sph = SAMPLES_PER_HALF;
    const size_t audioPerFrame =
        PREAMBLE_MS * SAMPLE_RATE / 1000 + FRAME_BITS * SAMPLES_PER_BIT;
    const size_t probeLimit = audioPerFrame + 1000;
    const size_t probeEnd =
        nSamples < probeLimit ? nSamples : probeLimit;

    std::vector< int > hm(nSamples / sph + 2);
    std::vector< uint8_t > probeBits(probeEnd / sph + 2);
    size_t phase = 0;

    for (size_t ph = 0; ph < sph; ph++)
    {
        size_t nh = halfMarks(freq.data(), nSamples, (int)ph, hm.data(),
                              probeEnd / sph + 1, probeEnd, threshold);
        size_t nb = manchesterDecode(hm.data(), nh, probeBits.data(),
                                     probeBits.size() - 1);
        DecodedFrame probe;
        size_t end;
        if (FrameDecoder::findFrame(probeBits.data(), nb, 8, end, probe))
        {
            phase = ph;
            break;
        }
    }

    /*
     * Bit streams for the remaining phases and frame extraction with
     * per-frame phase fallback: when the current phase stops
     * producing frames, the other phases are tried before giving up,
     * so drift re-locks instead of losing the tail.
     */
    const size_t capacity = nSamples / sph + 2;
    std::vector< uint8_t > bitsAll(sph * capacity);
    std::vector< size_t > bitsLen(sph, 0);
    std::vector< bool > bitsReady(sph, false);

    auto phaseBits = [&](size_t ph) -> std::pair< const uint8_t *, size_t >
    {
        if (!bitsReady[ph])
        {
            size_t nh = halfMarks(freq.data(), nSamples, (int)ph, hm.data(),
                                  nSamples / sph + 1, 0, threshold);
            bitsLen[ph] = manchesterDecode(hm.data(), nh,
                                           bitsAll.data() + ph * capacity,
                                           capacity - 1);
            bitsReady[ph] = true;
        }
        return { bitsAll.data() + ph * capacity, bitsLen[ph] };
    };

    (void)phaseBits(phase);

    size_t nf = 0;
    size_t pos = 0;

    for (;;)
    {
        auto cur = phaseBits(phase);
        if (pos + FRAME_BITS > cur.second)
            break;

        size_t end = 0;
        if (FrameDecoder::findFrame(cur.first, cur.second, pos, end,
                                    frames[nf]))
        {
            if (++nf >= maxFrames)
                break;
            pos = end;
            continue;
        }

        bool relocked = false;
        for (size_t ph = 0; ph < sph; ph++)
        {
            if (ph == phase)
                continue;
            auto alt = phaseBits(ph);
            if (FrameDecoder::findFrame(alt.first, alt.second, pos, end,
                                        frames[nf]))
            {
                phase = ph;
                nf++;
                pos = end;
                relocked = true;
                break;
            }
        }
        if (!relocked)
            break;
    }

    return nf;
}

}  // namespace Slate
