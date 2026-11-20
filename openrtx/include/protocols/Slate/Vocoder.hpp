/*
 * SPDX-FileCopyrightText: Copyright 2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef SLATE_VOCODER_H
#define SLATE_VOCODER_H

#include "protocols/Slate/Datatypes.hpp"
#include <cstdint>
#include <cstddef>

#ifndef __cplusplus
#error This header is C++ only!
#endif

namespace Slate
{

/**
 * codec2 1600 vocoder glue for SLATE voice frames: one SLATE payload
 * carries two 40 ms codec2 frames (80 ms of speech).
 *
 * The codec2-vhf states are large and opaque: allocated on the heap
 * at init(), freed at terminate(), same placement rule as the M17
 * codec path.
 */
class Vocoder
{
public:

    static constexpr size_t SPEECH_SAMPLES = 640;  ///< 2 x 320 (80 ms)

    Vocoder();
    ~Vocoder();

    /**
     * Allocate and initialise the codec states.
     */
    void init();

    /**
     * Free the codec states.
     */
    void terminate();

    /**
     * Encode 640 speech samples (8 kHz) into one SLATE payload.
     */
    void encode(const int16_t *speech, payload_t& payload);

    /**
     * Decode one SLATE payload into 640 speech samples (8 kHz).
     */
    void decode(const payload_t& payload, int16_t *speech);

private:

    void *encoder;
    void *decoder;
};

}  // namespace Slate

#endif  // SLATE_VOCODER_H
