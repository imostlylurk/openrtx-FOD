/*
 * SPDX-FileCopyrightText: Copyright 2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/*
 * FreeDV 2400B codec glue: codec2 1300 encode/decode determinism and
 * the voice frame round trip through the framing layer.
 */

#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstring>
#include "protocols/FreeDV/Constants.hpp"
#include "protocols/FreeDV/Datatypes.hpp"
#include "protocols/FreeDV/Vocoder.hpp"
#include "protocols/FreeDV/FrameEncoder.hpp"
#include "protocols/FreeDV/FrameDecoder.hpp"

using namespace FreeDV;

TEST_CASE("FDV codec2 1300 glue is deterministic")
{
    Vocoder vocoder;
    vocoder.init();

    /* Deterministic synthetic speech-ish input */
    int16_t speech[Vocoder::SPEECH_SAMPLES];
    for (size_t i = 0; i < Vocoder::SPEECH_SAMPLES; i++)
        speech[i] = (int16_t)(8000.0f
            * sinf(2.0f * (float)M_PI * 200.0f * (float)i / 8000.0f));

    codecFrame_t a, b;
    vocoder.encode(speech, a);
    vocoder.encode(speech, b);
    CHECK(a == b);

    int16_t out[Vocoder::SPEECH_SAMPLES];
    vocoder.decode(a, out);

    float energy = 0.0f;
    for (size_t i = 0; i < Vocoder::SPEECH_SAMPLES; i++)
        energy += (float)out[i] * (float)out[i];
    CHECK(energy > 0.0f);

    vocoder.terminate();
}

TEST_CASE("FDV voice round trips through the framing layer")
{
    Vocoder vocoder;
    vocoder.init();

    int16_t speech[Vocoder::SPEECH_SAMPLES];
    for (size_t i = 0; i < Vocoder::SPEECH_SAMPLES; i++)
        speech[i] = (int16_t)(6000.0f
            * sinf(2.0f * (float)M_PI * 150.0f * (float)i / 8000.0f));

    codecFrame_t tx;
    vocoder.encode(speech, tx);

    frame_t frame;
    proto_t proto = { 1, 2, 3 };
    vc_t vc = { 0, 1 };
    FrameEncoder::buildVoiceFrame(tx, &proto, &vc, frame);

    FrameDecoder decoder;
    for (int i = 0; i < 3; i++)
    {
        DecodeResult r = decoder.feed(frame);
        if (r.extracted && decoder.synchronized())
        {
            CHECK(decoder.getCodec2() == tx);
            /* Varicode bits replace protocol bits 18/19 on the wire */
            proto_t protoRx = proto;
            protoRx[2] = (uint8_t)((proto[2] & 0xC0) | (vc[0] << 5)
                                                     | (vc[1] << 4));
            CHECK(decoder.getProto() == protoRx);
            CHECK(decoder.getVc() == vc);
        }
    }
    CHECK(decoder.synchronized());

    vocoder.terminate();
}
