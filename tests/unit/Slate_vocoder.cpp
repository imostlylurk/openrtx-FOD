/*
 * SPDX-FileCopyrightText: Copyright 2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/*
 * SLATE codec glue: codec2 1600 determinism and the voice payload
 * round trip through the framing layer.
 */

#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstring>
#include "protocols/Slate/Constants.hpp"
#include "protocols/Slate/Datatypes.hpp"
#include "protocols/Slate/Vocoder.hpp"
#include "protocols/Slate/FrameEncoder.hpp"
#include "protocols/Slate/FrameDecoder.hpp"

using namespace Slate;

TEST_CASE("SLATE codec2 1600 glue is deterministic")
{
    Vocoder vocoder;
    vocoder.init();

    int16_t speech[Vocoder::SPEECH_SAMPLES];
    for (size_t i = 0; i < Vocoder::SPEECH_SAMPLES; i++)
        speech[i] = (int16_t)(8000.0f
            * sinf(2.0f * (float)M_PI * 180.0f * (float)i / 8000.0f));

    payload_t a, b;
    vocoder.encode(speech, a);

    /* codec2 1600 interpolates across frames, so the encoder carries
     * state: determinism is asserted from a fresh init, not from
     * encoding the same block twice in a row */
    Vocoder vocoder2;
    vocoder2.init();
    vocoder2.encode(speech, b);
    CHECK(a == b);

    int16_t out[Vocoder::SPEECH_SAMPLES];
    vocoder.decode(a, out);
    float energy = 0.0f;
    for (size_t i = 0; i < Vocoder::SPEECH_SAMPLES; i++)
        energy += (float)out[i] * (float)out[i];
    CHECK(energy > 0.0f);

    vocoder.terminate();
}

TEST_CASE("SLATE voice payload round trips through the framing layer")
{
    Vocoder vocoder;
    vocoder.init();

    int16_t speech[Vocoder::SPEECH_SAMPLES];
    for (size_t i = 0; i < Vocoder::SPEECH_SAMPLES; i++)
        speech[i] = (int16_t)(6000.0f
            * sinf(2.0f * (float)M_PI * 120.0f * (float)i / 8000.0f));

    payload_t payload;
    vocoder.encode(speech, payload);

    frameBits_t bits;
    FrameEncoder::buildFrame(FrameType::VOICE, false, payload, bits);

    DecodedFrame frame;
    size_t end;
    REQUIRE(FrameDecoder::findFrame(bits.data(), bits.size(), 0, end,
                                    frame));
    CHECK(frame.type == FrameType::VOICE);
    CHECK(frame.payload == payload);

    vocoder.terminate();
}
