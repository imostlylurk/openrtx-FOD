/*
 * SPDX-FileCopyrightText: Copyright 2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef SLATE_DEMODULATOR_H
#define SLATE_DEMODULATOR_H

#include "protocols/Slate/Datatypes.hpp"
#include "protocols/Slate/Constants.hpp"
#include <cstdint>
#include <cstddef>

#ifndef __cplusplus
#error This header is C++ only!
#endif

namespace Slate
{

/**
 * SLATE burst demodulator, a port of the reference receiver
 * (SLATE-Protocol/c/slate_audio.c).
 *
 * Tone detection is FM discrimination (31-tap Hamming Hilbert FIR to
 * quadrature, atan2 of the phase difference, 4-sample moving-average
 * smoothing): at 4800 baud each half-bit is 10 samples, too short for
 * DFT tone separation. Because the discriminator works on phase
 * differences, it is blind to audio polarity. Half-bit decisions are
 * sampled at the centres, Manchester decoded, and the sampling phase
 * is the one (of the ten) whose UW candidate is FEC-validated.
 *
 * This is the block-oriented burst shape of the reference tool:
 * the whole transmission is processed at once. A streaming,
 * OpMode-shaped integration will rework buffering.
 */
class Demodulator
{
public:

    /**
     * Prepare tables (idempotent).
     */
    static void init();

    /**
     * Demodulate a complete transmission.
     *
     * @param samples: float samples, nominal range +-1.
     * @param nSamples: sample count.
     * @param frames: output frame array.
     * @param maxFrames: capacity of the frame array.
     * @return number of FEC-valid frames extracted.
     */
    static size_t demodulate(const float *samples, size_t nSamples,
                             DecodedFrame *frames, size_t maxFrames);

private:

    static void hilbert(const float *samples, size_t n, float *q);
    static void fmDiscriminate(const float *samples, size_t n, float *freq);
    static void lowpass(const float *in, float *out, size_t n);
    static size_t halfMarks(const float *freq, size_t n, int phase,
                            int *halfMarks, size_t maxHalf, size_t end);
    static size_t manchesterDecode(const int *halfMarks, size_t nHalf,
                                   uint8_t *bits, size_t maxBits);
};

}  // namespace Slate

#endif  // SLATE_DEMODULATOR_H
