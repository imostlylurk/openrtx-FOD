/*
 * SPDX-FileCopyrightText: Copyright 2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Faithful port of the reference SLATE burst demodulator
 * (SLATE-Protocol/c/slate_audio.c): Hilbert FIR FM discrimination,
 * 4-tap moving average smoothing, half-bit centre sampling at all ten
 * phases with FEC-validated phase selection, Manchester decode with
 * best-effort violation handling, and the UW scan rules of the
 * reference (exact pass, fuzzy pass, destroyed-frame skip).
 */

#include "protocols/Slate/Demodulator.hpp"
#include "protocols/Slate/FrameDecoder.hpp"

#include <cmath>
#include <vector>

namespace Slate
{

static constexpr int HILBERT_N   = 31;
static constexpr int HILBERT_MID = 15;
static float hilbertH[HILBERT_N];
static bool tablesReady = false;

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

void Demodulator::lowpass(const float *in, float *out, size_t n)
{
    constexpr int width = 4;
    const int hw = width / 2;

    for (size_t i = 0; i < n; i++)
    {
        long lo = (long)i - hw;
        long hi = (long)i + hw + 1;
        if (lo < 0)
            lo = 0;
        if (hi > (long)n)
            hi = (long)n;
        float acc = 0.0f;
        for (long j = lo; j < hi; j++)
            acc += in[j];
        out[i] = acc / (float)(hi - lo);
    }
}

size_t Demodulator::halfMarks(const float *freq, size_t n, int phase,
                              int *halfMarks, size_t maxHalf, size_t end)
{
    const size_t sph = SAMPLES_PER_HALF;
    const size_t center = sph / 2;
    size_t limit = (end > 0 && end < n) ? end : n;
    if (limit > n - center)
        limit = n - center;

    size_t count = 0;
    for (size_t pos = (size_t)phase; pos < limit && count < maxHalf;
         pos += sph)
    {
        halfMarks[count++] = (freq[pos + center] < FREQ_THRESHOLD) ? 1 : 0;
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

    /* FM discriminate + smooth */
    std::vector< float > freq(nSamples);
    fmDiscriminate(samples, nSamples, freq.data());
    std::vector< float > smooth(nSamples);
    lowpass(freq.data(), smooth.data(), nSamples);

    /*
     * Phase search: the probe window must cover a full burst (wake
     * tone + UW + codeword) so FEC-validated sync can decode the
     * first frame inside the probe. Take the first phase that works.
     */
    const size_t sph = SAMPLES_PER_HALF;
    const size_t audioPerFrame =
        PREAMBLE_MS * SAMPLE_RATE / 1000 + FRAME_BITS * SAMPLES_PER_BIT;
    const size_t probeLimit = audioPerFrame + 1000;
    const size_t probeEnd =
        nSamples < probeLimit ? nSamples : probeLimit;

    std::vector< int > hm(nSamples / sph + 2);
    std::vector< uint8_t > probeBits(4096);
    size_t bestPhase = 0;

    for (size_t ph = 0; ph < sph; ph++)
    {
        size_t nh = halfMarks(smooth.data(), nSamples, (int)ph, hm.data(),
                              probeEnd / sph + 1, probeEnd);
        size_t nb = manchesterDecode(hm.data(), nh, probeBits.data(),
                                     probeBits.size() - 1);
        DecodedFrame probe;
        size_t end;
        if (FrameDecoder::findFrame(probeBits.data(), nb, 8, end, probe))
        {
            bestPhase = ph;
            break;
        }
    }

    /* Full pass at the chosen phase */
    size_t nh = halfMarks(smooth.data(), nSamples, (int)bestPhase, hm.data(),
                          nSamples / sph + 1, 0);
    std::vector< uint8_t > bits(nSamples / sph + 2);
    size_t nBits = manchesterDecode(hm.data(), nh, bits.data(),
                                    bits.size() - 1);

    /* Extract every FEC-valid frame */
    size_t nf = 0;
    size_t pos = 0;
    while (pos + FRAME_BITS <= nBits && nf < maxFrames)
    {
        size_t end;
        if (!FrameDecoder::findFrame(bits.data(), nBits, pos, end,
                                     frames[nf]))
            break;
        nf++;
        pos = end;
    }

    return nf;
}

}  // namespace Slate
