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
 * SLATE burst demodulator.
 *
 * Tone detection is FM discrimination (31-tap Hamming Hilbert FIR to
 * quadrature, atan2 of the phase difference), DC-corrected and with
 * half-bit decisions integrated over the central part of each
 * half-bit: at 4800 baud each half-bit is 10 samples, too short for
 * DFT tone separation. The bit stream is produced for all ten
 * half-bit phases and the frame extractor re-evaluates the phase at
 * every frame (FEC-validated). Because the discriminator works on
 * phase differences, it is blind to audio polarity; a channel that
 * swaps the tone pair complements every Manchester bit, which the
 * inverted unique words absorb.
 *
 * This is the block-oriented burst shape: the whole transmission is
 * processed at once. A streaming, OpMode-shaped integration will
 * rework buffering.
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
    static size_t halfMarks(const float *freq, size_t n, int phase,
                            int *halfMarks, size_t maxHalf, size_t end,
                            float threshold);
    static size_t manchesterDecode(const int *halfMarks, size_t nHalf,
                                   uint8_t *bits, size_t maxBits);
};

}  // namespace Slate

#endif  // SLATE_DEMODULATOR_H
