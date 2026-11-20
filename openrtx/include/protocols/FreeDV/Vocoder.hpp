/*
 * SPDX-FileCopyrightText: Copyright 2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef FDV_VOCODER_H
#define FDV_VOCODER_H

#include "protocols/FreeDV/Datatypes.hpp"
#include <cstdint>
#include <cstddef>

#ifndef __cplusplus
#error This header is C++ only!
#endif

namespace FreeDV
{

/**
 * codec2 1300 vocoder glue for FreeDV 2400B: 320 speech samples
 * (40 ms at 8 kHz) in, 52 bits in 7 bytes out, and back.
 *
 * The codec2-vhf states are large and opaque: they are allocated on
 * the heap at init() and freed at terminate(), following the same
 * placement rule as the M17 codec path.
 */
class Vocoder
{
public:

    static constexpr size_t SPEECH_SAMPLES = 320;

    Vocoder();
    ~Vocoder();

    /**
     * Allocate and initialise the encoder and decoder states.
     */
    void init();

    /**
     * Free the codec states.
     */
    void terminate();

    /**
     * Encode 320 speech samples into one codec2 1300 frame.
     *
     * @param speech: 320 samples at 8 kHz.
     * @param bits: output 7 byte frame.
     */
    void encode(const int16_t *speech, codecFrame_t& bits);

    /**
     * Decode one codec2 1300 frame into 320 speech samples.
     *
     * @param bits: 7 byte frame.
     * @param speech: output 320 samples at 8 kHz.
     */
    void decode(const codecFrame_t& bits, int16_t *speech);

private:

    void *encoder;  ///< Opaque codec2_vhf encoder state.
    void *decoder;  ///< Opaque codec2_vhf decoder state.
};

}  // namespace FreeDV

#endif  // FDV_VOCODER_H
