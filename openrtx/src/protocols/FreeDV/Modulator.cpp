/*
 * SPDX-FileCopyrightText: Copyright 2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "protocols/FreeDV/Modulator.hpp"

namespace FreeDV
{

void Modulator::sendFrame(const frame_t& frame, float *baseband)
{
    constexpr size_t Ts = SAMPLES_PER_SYMBOL;

    for (size_t i = 0; i < frame.size(); i++)
    {
        /* First Manchester half: zero -> -1, one -> +1 */
        float first = frame[i] ? 1.0f : -1.0f;
        for (size_t j = 0; j < Ts; j++)
            baseband[j + i * Ts * 2] = first;

        /* Second half is the complement */
        for (size_t j = 0; j < Ts; j++)
            baseband[Ts + j + i * Ts * 2] = -first;
    }
}

}  // namespace FreeDV
