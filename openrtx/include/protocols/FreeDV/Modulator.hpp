/*
 * SPDX-FileCopyrightText: Copyright 2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef FDV_MODULATOR_H
#define FDV_MODULATOR_H

#include "protocols/FreeDV/Datatypes.hpp"
#include "protocols/FreeDV/Constants.hpp"
#include <cstdint>
#include <cstddef>

#ifndef __cplusplus
#error This header is C++ only!
#endif

namespace FreeDV
{

/**
 * FreeDV 2400B modulator: Manchester-encoded 2FSK.
 *
 * Each frame bit becomes two symbols (+1,-1 for a zero, -1,+1 for a
 * one) held for SAMPLES_PER_SYMBOL samples each, producing a +-1.0
 * baseband meant to feed the FM deviation of an ordinary voice
 * channel. The spectrum is shaped entirely by the analog FM path:
 * the modulator emits rectangular symbols by design (the Manchester
 * transition density keeps a clock line at SYMBOL_RATE/2).
 */
class Modulator
{
public:

    /**
     * Modulate one 96 bit frame into FRAME_SAMPLES +-1.0 samples.
     *
     * @param frame: unpacked frame bits.
     * @param baseband: output buffer, FRAME_SAMPLES floats.
     */
    void sendFrame(const frame_t& frame, float *baseband);
};

}  // namespace FreeDV

#endif  // FDV_MODULATOR_H
