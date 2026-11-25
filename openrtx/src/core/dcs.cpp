/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <cmath>
#ifdef DCS_DEBUG
#include <cstdio>
#endif
#include "core/dcs.hpp"

/*
 * The publicly assigned DCS codes (023 ... 754). Identical table across
 * the Motorola DPL, GMRS and Chinese-handheld literature.
 */
static const int16_t dcsTable[104] = {
     23,  25,  26,  31,  32,  36,  43,  47,  51,  53,
     54,  65,  71,  72,  73,  74, 114, 115, 116, 122,
    125, 131, 132, 134, 143, 145, 152, 155, 156, 162,
    165, 172, 174, 205, 212, 223, 225, 226, 243, 244,
    245, 246, 251, 252, 255, 261, 263, 265, 266, 271,
    274, 306, 311, 315, 325, 331, 332, 343, 346, 351,
    356, 364, 365, 371, 411, 412, 413, 423, 431, 432,
    445, 446, 452, 454, 455, 462, 464, 465, 466, 503,
    506, 516, 523, 526, 532, 546, 565, 606, 612, 624,
    627, 631, 632, 654, 662, 664, 703, 712, 723, 731,
    732, 734, 743, 754,
};

int Dcs::codeIndexFromValue(int32_t value)
{
    for (size_t i = 0; i < CODE_COUNT; i++)
        if (dcsTable[i] == value)
            return static_cast<int>(i);
    return -1;
}

int32_t Dcs::codeValueFromIndex(uint8_t index)
{
    return (index < CODE_COUNT) ? dcsTable[index] : -1;
}

/*
 * Pack three display digits into the transmitted data-field order:
 * ones digit first (its LSB transmitted first), then tens, then
 * hundreds — so the first bit on the wire is the LSB of the ones digit.
 */
static uint16_t packDigits(uint8_t h, uint8_t t, uint8_t o)
{
    return static_cast<uint16_t>(o | (t << 3) | (h << 6));
}

uint16_t Dcs::dqtWord(uint8_t h, uint8_t t, uint8_t o)
{
    uint16_t data = packDigits(h, t, o);
    uint16_t parity = 1;
    for (uint16_t v = data; v; v >>= 1)
        parity ^= v & 1;   // chosen so the 10 transmitted bits are odd
    return static_cast<uint16_t>(data | (parity << 9));
}

/*
 * (23,12) Golay systematic word: data field first, remainder as check.
 * Generator x^11 + x^10 + x^6 + x^5 + x^4 + x^2 + 1.  The remainder is
 * placed in the last 11 transmitted positions; the first transmitted
 * bit is bit 0 of the return value.
 */
static uint32_t golay2312Remainder(uint32_t data12)
{
    const uint32_t gen = 0xC75u;
    // Long division of data12 * x^11 by gen, MSB-of-data-first over the
    // transmitted order.  Data occupies positions 22..11 of the word.
    uint32_t v = data12 << 11;
    for (int i = 22; i >= 11; i--)
        if ((v >> i) & 1u)
            v ^= gen << (i - 11);
    return v & 0x7FFu;
}

uint32_t Dcs::cdcssWord(uint8_t h, uint8_t t, uint8_t o)
{
    // 12 data bits in transmit order: 9 code bits (same digit packing),
    // then the fixed "001".
    uint32_t data12 = packDigits(h, t, o);
    data12 |= 1u << 9;  // fixed bits 001 in transmit order: 0,0,1
    uint32_t check = golay2312Remainder(data12);
    // Bit 0 of the return value is transmitted first: data occupies the
    // low 12 bits, check the high 11.
    return data12 | (check << 12);
}

/* ------------------------------------------------------------------ */

void Dcs::configure(uint32_t rate, Framing f)
{
    sampleRate = rate;
    framing    = f;
    bitSamples = static_cast<float>(rate) /
                 ((f == Framing::DQT) ? DQT_BITRATE : CDCSS_BITRATE);
    // DQT is 11 bits: an always-tone start bit, nine data bits, one
    // parity bit.  The start bit is the polarity reference that makes
    // "Normal" vs "Inverted" (whose word complements data+parity but
    // never the start) decidable, and it guarantees the burst opens
    // with tone for the onset edge to lock onto.
    wordBits = (f == Framing::DQT) ? 11 : 23;

    coeff    = 2.0f * std::cos(2.0f * static_cast<float>(M_PI) *
                               TONE_HZ / static_cast<float>(rate));
    // Quiet, in samples, before the floor resyncs and the armed
    // tracker releases — long enough that no zero-run inside a word
    // reaches it, short enough that a real inter-word gap does.
    // DQT words carry at most a six-bit zero-run (~160 samples);
    // transmitters repeat the word tens to hundreds of bit-times
    // later.  CDCSS is continuous, so only the (23,12)-word-scale
    // figure keeps its interior from posing as a gap.
    quietNeed = (f == Framing::DQT) ? 300u
        : static_cast<uint32_t>(2.0f * static_cast<float>(wordBits) *
                                bitSamples);
    blkN = 0;
    // Hann taper sized for the nominal bit window; blocks are +-1
    // sample off this length and the shape difference is negligible.
    {
        float n = (bitSamples > 2.0f) ? bitSamples : 2.0f;
        for (int k = 0; k < 64; k++)
            hannTab[k] = 0.5f - 0.5f * std::cos(2.0f * static_cast<float>(M_PI) *
                                                static_cast<float>(k) / (n - 1.0f));
    }
    refPower = 0.0f;
    samplePos = 0;
    gridRef = 0;
    lastMatchBits = 0;
    lastDriftBits = 0;
    prevSub = 0.0f;
    env2 = 0.0f;
    bitArmed = false;
    envFloor = -1.0f;
    quietSamples = 0;
    edgeRun = 0;
    pos = 0;
    nbits = 0;
    words = 0;
    opens = 0;
    openCode = -1;
    openInverted = false;
    openMs = 0;
    zeroRun = 0;
    nwin = 0;
    last = {-1, false, 0};
}

/*
 * After moving the bit grid (onset snap or narrowband fallback), the
 * bit that spans the anchor must not lose the samples it already
 * consumed: refill the working block from the sample history so the
 * live window closes on the true bit boundary with every sample of
 * its bit exactly once.  Without this, the re-anchored receiver either
 * duplicates the anchor bit (partial window + full window) or drops it
 * (short stub discarded), and one duplicated or dropped bit rotates
 * every subsequent word of a continuous CDCSS stream out of reach.
 */
void Dcs::prefillFromGrid()
{
    uint32_t rem = (samplePos > gridRef) ? (samplePos - gridRef) : 0u;
    if (rem >= 64u)
        rem = 0u;  // anchor older than the block: start fresh
    blkN = static_cast<uint16_t>(rem);
    for (uint16_t k = 0; k < rem; k++)
        blk[k] = static_cast<float>(sbuf[(gridRef + k) & 255u]) *
                 (1.0f / 32768.0f);
    prevSub = std::fmod(static_cast<float>(samplePos - gridRef), bitSamples);
}

void Dcs::feed(const int16_t *samples, size_t count, uint32_t msNow)
{
    for (size_t i = 0; i < count; i++)
    {
        float x = static_cast<float>(samples[i]) * (1.0f / 32768.0f);
        sbuf[samplePos & 255u] = samples[i];

        // Sample-rate envelope for word-onset detection.
        env2 += 0.25f * (x * x - env2);
        // Recent-minimum envelope with recovery: a pure minimum
        // collapses arbitrarily low over long silences and then noise
        // spikes pass the edge test, snapping the grid to junk (which
        // decodes as table-valid ghosts).  Recovering toward the live
        // envelope in a few milliseconds keeps the threshold at a
        // plausible onset-jump multiple of the CURRENT noise floor;
        // the +1e-7 offset escapes exact-zero lock-in.
        // Slow envelope for the edge test.  A recent-MINIMUM floor
        // cannot work: min() pins it to the live envelope and noise
        // peaks cross it; a slow EMA stays at the ambient level that
        // a real 1500 Hz onset jumps well above (>= 20 dB) and that
        // noise alone never does (correlated with its own average).
        // The floor is the ambient (no-word) envelope level.  One
        // predicate, "ambient-ish = env2 below 2x floor", drives both
        // the quiet counter and the floor chase:
        //  - bursts (env2 >= 2x floor) freeze the floor, tone decay
        //    tails included, so a word can never lift its own
        //    detection threshold;
        //  - a floor that has drifted too LOW still ratchets back up:
        //    envelope dips below 2x floor pull it toward the ambient
        //    they dipped to.  Gating the chase on the quiet counter
        //    itself deadlocks (floor below half ambient => counter
        //    never fills => floor never recovers => armed tracker
        //    never releases => the next word's onset is blocked);
        //    chasing whenever env2 < 5x floor instead lets it climb
        //    the falling edge of every tone bit until it swallows
        //    the signal.
        // Bootstrap takes the first estimate only after the envelope
        // filter has settled, and the floor stays at the -1 sentinel
        // (edge test blocked) until then, so a quantisation dip at
        // sample zero cannot seed a dead floor.
        const bool ambientish = (env2 < (2.0f * envFloor + 1e-6f));
        // Leaky, not consecutive: the fast envelope wobbles above
        // 2x floor one sample in fifty at any level, so a strict run
        // counter practically never fills a word-scale need, the
        // armed tracker never releases, and the next word's onset
        // cannot re-anchor.  A burst drains the leak faster than
        // ambient fills it (160-sample zero runs inside a DQT word
        // still cannot reach a 300-sample need), so release timing
        // keeps its meaning.
        if (ambientish)
            quietSamples++;
        else if (quietSamples > 0)
            quietSamples--;
        if (envFloor < 0.0f)
        {
            if (samplePos >= 32u)
                envFloor = env2;
        }
        else if (ambientish)
            envFloor += 0.02f * (env2 - envFloor);
#ifdef DCS_DEBUG
        if (samplePos >= 470 && samplePos <= 680 && (samplePos % 10) == 0)
            printf("F sp=%u env2=%.6f floor=%.6f er=%u arm=%d q=%u\n",
                   samplePos, env2, envFloor, edgeRun, (int)bitArmed,
                   quietSamples);
#endif
        samplePos++;

        // Block Goertzel at TONE_HZ over exactly one bit window; the
        // block state is reset at every window boundary so tone never
        // rings into the following silence bit.
        if (blkN < 64u)
            blk[blkN++] = x;

        // Bit-grid position; a wrap marks the window boundary. The grid
        // is anchored to a detected word onset (tone edge after idle),
        // which is what the historical "start bit" buys: every bit is
        // sampled dead center regardless of where transmission started.
        float sub = std::fmod(static_cast<float>(samplePos - gridRef),
                              bitSamples);
        bool boundary = (sub < prevSub);
        prevSub = sub;

        // Word onset: tone edge found part-way through the current
        // window.  Re-anchor the grid to the edge (the envelope lags
        // about four samples) and restart the window; every remaining
        // bit of this word is then sampled dead center.  An edge within
        // a couple samples of a boundary needs no snap.  The
        // free-running bootstrap still works: once any tone window has
        // been seen, tonePower is known for the rest of the session.
        // Onset = fast envelope crossing eight times its recent
        // minimum, an edge test noise alone (a flat envelope) cannot
        // pass.  Gating on tonePower instead lets the snap fire on
        // noise bursts, because tonePower bootstraps to a noise-scale
        // value before any real tone has been seen.
        // A spike equal to the step response of the EMA is not an
        // onset; require the excess to persist for several samples.
        // 4x the ambient envelope: at 10 dB SNR the tone envelope is
        // only ~10x ambient, while Gaussian wobble of the fast envelope
        // around its own slow average stays under ~2x.
        // 5x the frozen ambient floor sustained 12 samples: Gaussian
        // wobble of the fast envelope can cross 5x briefly but cannot
        // hold it with its short memory, while any burst at >= 14 dB
        // SNR exceeds 5x for its entire length.
        // 2.5x the frozen ambient floor with leaky persistence: the
        // envelope's own ripple (1500 Hz sampled at 8 kHz dips the
        // 4-sample EMA hard twice per period) breaks any strict run,
        // while noise alone — P(>2.5x) a few percent — leaks away
        // faster than it accumulates and cannot reach the count.
        if ((envFloor >= 0.0f) && (env2 > (2.5f * envFloor)))
            edgeRun += 2u;
        else if (edgeRun > 0u)
            edgeRun--;
        // No idle-count gate here: a noisy squelch tail keeps the bit
        // tracker busy and would veto legitimate onsets.  BitArmed and
        // the frozen-floor edge test are the guards; the floor cannot
        // be lifted by the burst it is about to detect because it only
        // resyncs in quiet that outlasts a word.
        if ((bitArmed == false) && (edgeRun >= 12u) && (env2 > 1e-4f))
        {
            if ((sub > 2.0f) && (sub < (bitSamples - 1.0f)))
            {
                // Anchor at (or slightly after) the onset.  An early
                // anchor is poison: the two samples of tone that land
                // in every following zero window read far above the
                // geometric-mean threshold and corrupt the bits.  A
                // late anchor is benign: tone windows merely lose a
                // few samples, and zero windows stay clean.  The edge
                // test itself crossed a couple samples past the onset,
                // which the edgeRun subtraction removes; +2 is the
                // safety margin.
                // samplePos - edgeRun returns to the crossing, and a
                // further -2 accounts for the EMA lag before the
                // crossing; net anchor lands a few samples around the
                // true onset, which the Hann taper absorbs either way.
                gridRef = (samplePos >= edgeRun + 2u)
                              ? (samplePos - edgeRun - 2u) : 0u;
                prefillFromGrid();
#ifdef DCS_DEBUG
                printf("SNAP sp=%u grid=%u er=%u floor=%.6f env2=%.6f\n",
                       samplePos, gridRef, edgeRun, envFloor, env2);
#endif
                // The word starts here; everything in the ring predates
                // the onset.  Without flushing, the first full slices
                // straddle the onset and a mid-word combination can
                // pass parity + table + tone and open on a ghost code
                // before the real word ever decodes.
                pos = 0;
                nbits = 0;
            }
            bitArmed = true;
            // The burst is confirmed: restart the quiet integration at
            // zero.  Its pre-onset windup (idle pads accumulate the
            // whole pad length) would otherwise keep the release branch
            // satisfied through the burst's own drain and re-arm the
            // tracker every couple of tone samples.
            quietSamples = 0;
            // Arming without re-anchoring (edge landed too close to a
            // window boundary for a useful snap) still means a burst
            // began HERE: flush the ring or the first full slice
            // straddles the onset and the inter-word views can pass
            // parity + table + tone on a mix of silence and word,
            // opening a ghost code on top of the real word.
            pos = 0;
            nbits = 0;
        }
        else if (quietSamples >= quietNeed)
        {
            // A long idle *may* be the inter-word gap: re-arm, but only
            // a confirmed silence window (below) proves the word really
            // ended.  Without that proof the leading silence of the next
            // word could itself be mistaken for an onset, re-snapshot
            // the grid mid-word and decode every digit shifted.
            bitArmed = false;
        }

        if (!boundary)
            continue;


        // Hann-windowed block Goertzel.  A rectangular block leaks
        // the edges of an adjacent tone into every neighbouring
        // zero-window ~20x above the noise floor, which the classifier
        // then mis-reads as tone; the taper suppresses those edges
        // while costing only ~3 dB on fully covered tone windows.
        float p = 0.0f;
        float mean = 0.0f;
        const uint16_t winN = blkN;
        {
            float gs1 = 0.0f, gs2 = 0.0f;
            for (uint16_t k = 0; k < blkN; k++)
            {
                float y = blk[k] * hannTab[k];
                float gs0 = y + coeff * gs1 - gs2;
                gs2 = gs1;
                gs1 = gs0;
            }
            if (blkN > 1u)
                p = gs1 * gs1 + gs2 * gs2 - coeff * gs1 * gs2;
            mean = (blkN > 1u) ? (p / static_cast<float>(blkN)) : 0.0f;
        }
        blkN = 0;
        nwin++;
        // A re-anchor can leave a stub window of a couple samples
        // before the first true boundary; it carries too few samples
        // to judge and would poison both classifier and cadence.
        // (Four samples of 1500 Hz still carry identifiable tone, so
        // only shorter stubs are dropped.)
        if (winN < 4u)
            continue;
#ifdef DCS_DEBUG
        if (nwin >= 24 && nwin <= 40) printf("W%u=%.5f ", nwin, mean);
        if (nwin == 40) printf("\n");
#endif

        if (refPower <= 0.0f)
            refPower = mean * 1.5f;

        bool bit = (mean > refPower);

        // Narrowband onset fallback.  The envelope edge test is a
        // wideband power step: below ~7 dB wideband SNR its 12-sample
        // persistence cannot hold against the envelope ripple, while
        // the 1500 Hz block Goertzel enjoys ~20 dB of processing gain
        // and classifies tone bits reliably far below that.  When a
        // tone bit arrives after a word-length run of zero windows,
        // the onset lies inside THIS window: locate it by scanning
        // suffix tone-energy densities (samples before the onset drag
        // a suffix's density down; from the onset onward the density
        // plateaus) and re-anchor the bit grid at the plateau edge.
        // ±2 samples, which the Hann taper absorbs.  The partial tone
        // window just classified becomes slot 0's neighbour; the ring
        // flush re-phases the word cadence so slot 1..wordBits are the
        // word's own bits.
        if (bit)
        {
            if (!bitArmed && zeroRun >= wordBits && winN > 8u)
            {
                float maxDens = 0.0f;
                uint16_t best = 0;
                for (uint16_t t = 0; t + 8u <= winN; t++)
                {
                    float s1 = 0.0f, s2 = 0.0f;
                    for (uint16_t k = t; k < winN; k++)
                    {
                        float g = blk[k] + coeff * s1 - s2;
                        s2 = s1;
                        s1 = g;
                    }
                    float e = s1 * s1 + s2 * s2 - coeff * s1 * s2;
                    float dens = e / static_cast<float>(winN - t);
                    if (dens > maxDens)
                    {
                        maxDens = dens;
                        best = t;
                    }
                }
                // Walk back from the densest suffix to the earliest
                // suffix still inside the plateau.
                uint16_t j = best;
                while (j > 0u)
                {
                    float s1 = 0.0f, s2 = 0.0f;
                    for (uint16_t k = j - 1u; k < winN; k++)
                    {
                        float g = blk[k] + coeff * s1 - s2;
                        s2 = s1;
                        s1 = g;
                    }
                    float e = s1 * s1 + s2 * s2 - coeff * s1 * s2;
                    if (e / static_cast<float>(winN - j + 1u) <
                        0.7f * maxDens)
                        break;
                    j--;
                }
                const uint32_t onset = samplePos - winN + j;
                // Re-anchor: boundaries move to onset + k*bitSamples,
                // anchored at the last one at or before the current
                // sample.  The window just classified is (a bit that
                // began at) the onset, so it becomes ring slot 0 and
                // the word cadence restarts with the word's own bits;
                // the short stub window until the first true boundary
                // is dropped by the winN guard above.
                gridRef = onset + static_cast<uint32_t>(
                                static_cast<float>(samplePos > onset
                                      ? samplePos - onset : 0u) /
                                bitSamples) *
                                bitSamples;
                prefillFromGrid();
                pos = 0;
                nbits = 0;
                lastMatchBits = 0;
                bitArmed = true;
                quietSamples = 0;
                zeroRun = 0;
#ifdef DCS_DEBUG
                printf("BNS sp=%u winN=%u j=%u grid=%u\n", samplePos, winN, j,
                       gridRef);
#endif
            }
            zeroRun = 0;
        }
        else
            zeroRun++;

        // Track tone and silence levels so the threshold follows
        // deviation and volume; converge toward the geometric mean.
        if (bit)
        {
            if (tonePower > 0.0f)
                tonePower += 0.10f * (mean - tonePower);
            else
                tonePower = mean;
        }
        else
        {
            if (noisePower >= 0.0f)
                noisePower += 0.05f * (mean - noisePower);
            else
                noisePower = mean;
        }
        // Slow leak keeps the tone/noise ratio honest after the burst
        // ends; without it the detector gate stays open forever.
        tonePower  += 0.002f * (mean - tonePower);
        if (noisePower >= 0.0f)
            noisePower += 0.002f * (mean - noisePower);
        if ((tonePower > 0.0f) && (noisePower >= 0.0f) &&
            (tonePower > noisePower * 2.0f))
            refPower = std::sqrt(tonePower * noisePower);
        else if (!bit)
            refPower += 0.01f * (mean * 2.5f - refPower);

        bits[pos] = bit ? 1 : 0;
        wpow[pos] = mean;
#ifdef DCS_DEBUG
        if (nwin >= 14 && nwin <= 140)
            fputc(bit ? '1' : '0', stderr);
        if (nwin == 80) printf("\n");
#endif
        pos = (pos + 1) % BITDEPTH;
        nbits++;

        // Continuous framings have no inter-word edge to re-anchor on,
        // so a grid that has drifted (or booted to a transition-
        // sampling phase) climbs one sample at a time until words
        // decode again.  The throttle must be independent of match
        // state: keyed on the match counter, a stream that never
        // matches advances the walk every single window and thrashes
        // the grid instead of searching it.
        if ((framing == Framing::CDCSS) &&
            ((nbits - lastDriftBits) > (wordBits / 4u + 1u)))
        {
            gridRef++;
            prevSub -= 1.0f;
            lastDriftBits = nbits;
        }

        // Evaluate at word cadence only (anchored by configure(), the
        // onset snap or the last consumed word), not every window: the
        // free-sliding views between words sample noise-and-tail slices
        // that can pass parity + table + tone and open on ghost codes.
        if (nbits >= wordBits && (nbits % wordBits) == 0u)
            considerWord(msNow);
    }
}

/*
 * ASK verification: every bit position where the received word claims
 * tone (and the candidate agrees, i.e. the bit was not error-corrected)
 * must have a window mean well above the tracked noise floor.  Noise
 * alone passes a parity/table test one window in ten; it cannot fake a
 * whole word of real tone windows.
 */
bool Dcs::verifyTone(uint32_t word, uint32_t candidate)
{
    const uint32_t diff = word ^ candidate;
    // With a perfectly-silent anchor noisePower is 0; an absolute floor
    // keeps the ASK test meaningful there while tracking the real noise
    // level whenever one exists.
    const float th = (5.0f * noisePower > 1e-5f) ? 5.0f * noisePower
                                                 : 1e-5f;
    float sum = 0.0f;
    for (uint16_t i = 0; i < wordBits; i++)
    {
        if (((word >> i) & 1u) == 0)
            continue;                    // claims silence: no demand
        if ((diff >> i) & 1u)
            continue;                    // error-corrected: exempt
        size_t idx = (pos + BITDEPTH - wordBits +
                      verifyPh + i) % BITDEPTH;
        if (wpow[idx] < th)
        {
            verifyScore = 0.0f;
            return false;
        }
        sum += wpow[idx];
    }

    // Completeness: no window inside the slice may carry tone that the
    // candidate leaves unclaimed.  Both receiver and candidate agree it
    // is silence, yet it burns at tone level — that is the signature of
    // a view whose word edges cut across the transmitter's, and it is
    // what separates the centre-aligned alignment from shifted ones of
    // the same burst (they ride on the same real tone, so any per-
    // window energy comparison between them is luck).
    const float hiTh = (2.0f * tonePower > 1e-5f) ? 2.0f * tonePower
                                                  : 1e-5f;
    for (uint16_t i = 0; i < wordBits; i++)
    {
        if (((word >> i) & 1u) != 0)
            continue;                    // claimed
        if ((diff >> i) & 1u)
            continue;                    // corrected bit: candidate says 1
        size_t idx = (pos + BITDEPTH - wordBits +
                      verifyPh + i) % BITDEPTH;
        if (wpow[idx] > hiTh)
        {
            verifyScore = 0.0f;
            return false;
        }
    }

    verifyScore = sum;
    return true;
}

void Dcs::considerWord(uint32_t msNow)
{
    // An ASK squelch signal drives a clear tone/silence split; noise
    // alone does not.  Without this gate the table + parity test matches
    // a random 11-bit window one time in twenty, which is not a squelch,
    // it is a slot machine.
    if (!((noisePower >= 0.0f) && (tonePower > 2.0f * noisePower)))
    {
#ifdef DCS_DEBUG
        if (nwin < 44) printf("GATEOFF nwin=%u tone=%.5f noise=%.5f\n",
                              nwin, tonePower, noisePower);
#endif
        return;
    }

    // CDCSS squelch truth: snapshot the raw decision window before any
    // table decoding can be fooled by the cyclic-shift ambiguity.  The
    // isOpen() correlation is computed against this, not against the
    // (fundamentally ambiguous) nearest table word.
    if (framing == Framing::CDCSS)
    {
        uint32_t raw = 0;
        for (uint16_t i = 0; i < wordBits; i++)
        {
            size_t idx = (pos + BITDEPTH - wordBits + i) % BITDEPTH;
            raw |= static_cast<uint32_t>(bits[idx]) << i;
        }
        cdcRaw = raw;
        cdcMs = msNow;
        cdcSeen = true;
    }

    // Word cadence, full phase search: slice the ring at every one of
    // the wordBits possible word offsets.  Cadence alone cannot
    // guarantee a window aligned to the transmitter's word boundary
    // (join mid-word, junk anchor), and a Golay slice at the wrong
    // offset never matches no matter how good the grid is.  Ghost
    // safety does not depend on cadence: a noise slice must pass
    // parity + table AND carry genuine tone in every claimed bit
    // window (5x the tracked noise floor) AND then match the channel's
    // specific code before the squelch opens — P per slice is e^-5 per
    // claimed bit against a table that rejects all-silence and
    // all-tone slices outright.
    // Candidate bookkeeping across ALL phases: the first valid slice
    // must not win outright.  The published codes are closed under
    // shifts, and a rotated slice near the true word can present a
    // different valid word (DQT parity/table) or a Golay neighbour of a
    // complement code (CDCSS) that passes the ASK check too, because
    // "close to a real codeword" means its claimed-tone bits do sit on
    // real tone windows.  The true alignment wins on evidence instead:
    // exact distance for CDCSS, tone energy support for DQT.
    int32_t bestVal = -1;
    bool bestInv = false;
    uint32_t bestDist = 24;
    float bestScore = -1.0f;

    for (uint8_t ph = 0; ph < wordBits; ph++)
    {
        verifyPh = ph;
        uint32_t word = 0;
        for (uint16_t i = 0; i < wordBits; i++)
        {
            size_t idx = (pos + BITDEPTH - wordBits + ph + i) % BITDEPTH;
            word |= static_cast<uint32_t>(bits[idx]) << i;
        }
#ifdef DCS_DEBUG
        if (framing == Framing::DQT)
            printf("PH ph=%u w=%03lx d356=%d\n", ph, (unsigned long)word,
                   -1);
        else
        {
            uint32_t w356 = cdcssWord(3, 5, 6);
            uint32_t x0 = w356 ^ word;
            int d0c = 0;
            while (x0) { x0 &= x0 - 1; d0c++; }
            printf("PH ph=%u w=%06lx d(356)=%d\n", ph, (unsigned long)word, d0c);
        }
#endif
        if (ph == 0)
        {
#ifdef DCS_DEBUG
            printf("\nSLICE nwin=%u pos=%zu nbits=%u grid=%u ring=", nwin, pos,
                   nbits, gridRef);
            for (uint16_t i = 0; i < 32; i++)
            {
                size_t idx = (pos + BITDEPTH - 32 + i) % BITDEPTH;
                printf("%u", bits[idx]);
            }
            printf("\n");
#endif
        }

        int32_t value = -1;
        bool inverted = false;
        float score = -1.0f;

        if (framing == Framing::DQT)
        {
            for (uint8_t pol = 0; pol < 2; pol++)
            {
                // Bit 0 of the stream is the start bit: tone in BOTH
                // polarities.  Everything else complements with the
                // polarity.
                if (((word >> 0) & 1u) == 0)
                    continue;
                uint32_t w = pol ? (~word & 0x7FEu) : (word >> 1);
                uint32_t data = w & 0x1FFu;
                uint8_t parity = (w >> 9) & 1u;
                uint8_t ones  = data & 7u;
                uint8_t tens  = (data >> 3) & 7u;
                uint8_t hund  = (data >> 6) & 7u;
                uint8_t p = 1;
                for (uint16_t v = data; v; v >>= 1)
                    p ^= v & 1;
                if ((p == parity) && Dcs::codeIndexFromValue(
                        hund * 100 + tens * 10 + ones) >= 0)
                {
                    // Rebuild the full transmitted stream (start bit
                    // + data + parity) at this polarity: every window
                    // it claims as tone must carry tone, and no
                    // window inside the slice may carry tone it does
                    // not claim.
                    uint32_t candidate = 1u |
                        (pol ? (~(data | (p << 9)) << 1)
                             : ((data | (p << 9)) << 1));
                    candidate &= 0x7FFu;
                    if (verifyTone(word, candidate))
                    {
#ifdef DCS_DEBUG
                        printf("DQTPH ph=%u pol=%u val=%d score=%.4f\n", ph,
                               pol, hund * 100 + tens * 10 + ones,
                               verifyScore);
#endif
                        // Shifted views of the same word are often
                        // table-valid too (the code set is shift
                        // closed).  They claim tone windows that
                        // straddle tone/silence boundaries, so the
                        // centre-aligned view carries strictly more
                        // tone energy per claimed bit.
                        value = static_cast<int32_t>(hund * 100 + tens *
                                                     10 + ones);
                        inverted = (pol == 1);
                        score = verifyScore;
                    }
                }
            }
        }
        else  // CDCSS: distance search against the 208 candidate words.
        {
            int best = -1;
            uint32_t bestLocalDist = 24;
            uint32_t bestWord = 0;
            for (uint8_t i = 0; i < CODE_COUNT; i++)
            {
                int32_t v = dcsTable[i];
                uint32_t w = cdcssWord(static_cast<uint8_t>(v / 100),
                                       static_cast<uint8_t>((v / 10) % 10),
                                       static_cast<uint8_t>(v % 10));
                for (uint8_t pol = 0; pol < 2; pol++)
                {
                    uint32_t t = pol ? (~w & 0x7FFFFFu) : w;
                    uint32_t x = t ^ word;
                    uint32_t d = 0;
                    while (x) { x &= x - 1; d++; }
                    if (d < bestLocalDist)
                    {
                        bestLocalDist = d;
                        best = (pol << 16) | static_cast<int>(v);
                        bestWord = t;
                    }
                    else if (d == bestLocalDist)
                    {
                        best = -2;  // ambiguous
                    }
                }
            }
            if (best >= 0 && bestLocalDist <= 3 &&
                verifyTone(word, bestWord))
            {
#ifdef DCS_DEBUG
                printf("CAND ph=%u word=%06lx dist=%u code=%ld inv=%u sc=%.4f\n",
                       ph, (unsigned long)word, bestLocalDist,
                       (long)(best & 0xFFFF), (unsigned)((best >> 16) & 1),
                       verifyScore);
#endif
                inverted = (best & 0x10000) != 0;
                value = best & 0xFFFF;
                score = verifyScore;
                // Distance dominates, ASK support breaks ties.
                if (bestVal >= 0 &&
                    (bestDist < bestLocalDist ||
                     (bestDist == bestLocalDist && bestScore >= score)))
                {
                    value = -1;
                }
                else
                {
                    bestDist = bestLocalDist;
                }
            }
        }

        if (value < 0)
            continue;
        if (framing == Framing::DQT && bestVal >= 0 && bestScore >= score)
            continue;

        bestVal = value;
        bestInv = inverted;
        bestScore = score;
    }

    if (bestVal >= 0)
    {
        // Word-boundary resync: consume the ring.  Without this, the
        // sliding views of a single word each get tested, and since
        // the published codes are closed under little shifting several
        // ghosts pass parity + table + tone in the same burst, wrecking
        // last-word reporting.
        nbits = 0;
        lastMatchBits = nbits;

        bitArmed = true;   // keep the grid that just decoded
        words++;
        last = {bestVal, bestInv, msNow};

        // Open on any verified word and refresh the timestamp.  The
        // window is consumed below, so noise cannot keep re-opening;
        // repeated transmissions extend the hold naturally.
        openCode = bestVal;
        openInverted = bestInv;
        openMs = msNow;
        opens++;
    }
}

bool Dcs::isOpen(uint8_t codeIndex, bool expectInverted,
                 uint32_t msNow) const
{
    if (framing == Framing::CDCSS)
    {
        // Cyclic correlation against the expected codeword: with Golay
        // d_min = 7 and cyclic closure, the 23 rotations of one code's
        // word (or its complement) are pairwise > 3 apart, so a window
        // within 3 identifies code AND polarity unambiguously even
        // though the raw decode names only some rotated table member.
        if (!cdcSeen)
            return false;
        const int32_t v = codeValueFromIndex(codeIndex);
        if (v < 0)
            return false;
        uint32_t w = cdcssWord(static_cast<uint8_t>(v / 100),
                               static_cast<uint8_t>((v / 10) % 10),
                               static_cast<uint8_t>(v % 10));
        if (expectInverted)
            w = ~w & 0x7FFFFFu;
        uint32_t rot = cdcRaw;
        bool found = false;
        for (uint8_t r = 0; r < 23; r++)
        {
            uint32_t x = rot ^ w;
            uint32_t d = 0;
            while (x) { x &= x - 1; d++; }
            if (d <= 3)
            {
                found = true;
                break;
            }
            // rotate right by one: bit i of the window takes the
            // (i-1)-th bit of the previous candidate.
            rot = ((rot >> 1) | (rot << 22)) & 0x7FFFFFu;
        }
        if (!found)
            return false;
        return (msNow - cdcMs) <= 700;
    }

    if (openCode < 0)
        return false;
    if (openInverted != expectInverted)
        return false;
    if (codeIndexFromValue(openCode) != static_cast<int>(codeIndex))
        return false;

    // DQT holds a full second-plus between repeated words.
    const uint32_t hold = DQT_HOLD_MS;

    return (msNow - openMs) <= hold;
}

/* ------------------------------------------------------------------ */

size_t Dcs::encode(int16_t *buf, size_t max, uint32_t rate, Framing f,
                   uint32_t word, float bitSamp, uint32_t *phaseSteps,
                   float amplitude, bool invert)
{
    // Direct DDS.  A power-of-two sine table cannot be used here: the
    // 1500/8000 ratio steps the table by exactly 2 slots and the output
    // degenerates into a staircased half-frequency.
    const float toneStep = static_cast<float>(TONE_HZ) /
                           static_cast<float>(rate);
    const uint16_t nBits = (f == Framing::DQT) ? 11 : 23;
    const uint16_t dataShift = (f == Framing::DQT) ? 1u : 0u;
    float phase = (phaseSteps != nullptr)
                    ? static_cast<float>(*phaseSteps) / 65536.0f
                    : 0.0f;
    size_t n = 0;

    for (uint16_t b = 0; b < nBits && n < max; b++)
    {
        // DQT bit 0 is the start bit: tone in both polarities.
        const bool startBit = (dataShift == 1u && b == 0u);
        bool bit = startBit
                     ? true
                     : (((word >> (b - dataShift)) & 1u) != 0);
        if (invert && !startBit) bit = !bit;
        size_t bitEnd = static_cast<size_t>((b + 1) * bitSamp);
        if (bitEnd > max) bitEnd = max;
        while (n < bitEnd)
        {
            float t = bit ? std::sin(2.0f * static_cast<float>(M_PI) *
                                     phase) : 0.0f;
            buf[n++] = static_cast<int16_t>(t * amplitude * 32767.0f);
            phase += toneStep;
            if (phase >= 1.0f) phase -= 1.0f;
        }
    }
    if (phaseSteps != nullptr)
        *phaseSteps = static_cast<uint32_t>(phase * 65536.0f);
    return n;
}

