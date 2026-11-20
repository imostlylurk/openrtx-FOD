/*
 * SPDX-FileCopyrightText: Copyright 2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef SLATE_MODULATOR_H
#define SLATE_MODULATOR_H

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
 * SLATE modulator: continuous-phase two-tone AFSK with Manchester
 * line coding.
 *
 * Bit 1 transmits mark(900 Hz) then space(2400 Hz), bit 0 the
 * reverse (spec 2.2). Tone phase carries across segment boundaries,
 * including the mark-tone wake segments ahead of and between frames,
 * so the waveform is exactly the one the reference encoder emits.
 */
class Modulator
{
public:

    Modulator();

    /**
     * Reset the tone phase accumulator (new transmission).
     */
    void reset();

    /**
     * Emit a mark-tone wake segment.
     *
     * @param ms: segment length in milliseconds.
     * @param out: output buffer, ms * SAMPLE_RATE / 1000 samples.
     * @return samples written.
     */
    size_t sendTone(size_t ms, int16_t *out);

    /**
     * Modulate one 192-bit frame.
     *
     * @param bits: unpacked frame bits.
     * @param out: output buffer, FRAME_BITS * SAMPLES_PER_BIT samples.
     * @return samples written.
     */
    size_t sendFrame(const frameBits_t& bits, int16_t *out);

private:

    double phase;  ///< Continuous tone phase, in radians.
};

}  // namespace Slate

#endif  // SLATE_MODULATOR_H
