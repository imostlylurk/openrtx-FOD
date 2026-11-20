/*
 * SPDX-FileCopyrightText: Copyright 2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Faithful port of the reference SLATE modulator
 * (SLATE-Protocol/c/slate_audio.c): double phase accumulator, double
 * sin(), 0.75 full-scale amplitude - bit-exact against the reference
 * WAV output on the same libm.
 */

#include "protocols/Slate/Modulator.hpp"

#include <cmath>

namespace Slate
{

Modulator::Modulator() : phase(0.0)
{
}

void Modulator::reset()
{
    phase = 0.0;
}

size_t Modulator::sendTone(size_t ms, int16_t *out)
{
    const double omegaM = 2.0 * M_PI * F_MARK / SAMPLE_RATE;
    const size_t n = ms * SAMPLE_RATE / 1000;

    for (size_t i = 0; i < n; i++)
    {
        out[i] = (int16_t)(0.75 * 32767.0 * sin(phase));
        phase += omegaM;
    }

    return n;
}

size_t Modulator::sendFrame(const frameBits_t& bits, int16_t *out)
{
    const double omegaM = 2.0 * M_PI * F_MARK / SAMPLE_RATE;
    const double omegaS = 2.0 * M_PI * F_SPACE / SAMPLE_RATE;
    size_t si = 0;

    for (size_t b = 0; b < bits.size(); b++)
    {
        /* bit 1: mark then space; bit 0: space then mark */
        double freqs[2];
        if (bits[b])
        {
            freqs[0] = omegaM;
            freqs[1] = omegaS;
        }
        else
        {
            freqs[0] = omegaS;
            freqs[1] = omegaM;
        }

        for (int h = 0; h < 2; h++)
        {
            for (size_t s = 0; s < SAMPLES_PER_HALF; s++)
            {
                out[si++] = (int16_t)(0.75 * 32767.0 * sin(phase));
                phase += freqs[h];
            }
        }
    }

    return si;
}

}  // namespace Slate
