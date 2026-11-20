/*
 * SPDX-FileCopyrightText: Copyright 2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/*
 * FreeDV 2400B "VHF frame A" framing: golden vectors generated from
 * the reference C implementation (codec2 freedv_vhf_framing.c) via
 * scripts/fdv2400b_goldens.c, plus encoder/decoder round trips,
 * polarity inversion and the UW sync state machine behaviour.
 */

#include <catch2/catch_test_macros.hpp>
#include <cstdio>
#include <cstring>
#include "protocols/FreeDV/Constants.hpp"
#include "protocols/FreeDV/Datatypes.hpp"
#include "protocols/FreeDV/FrameEncoder.hpp"
#include "protocols/FreeDV/FrameDecoder.hpp"

#include "FDV2400B_goldens.inc"

using namespace FreeDV;

/* Same 16 bit LFSR, seed and consumption order as the generator
 * script, so the byte streams below are identical. */
struct Lfsr
{
    uint16_t state = 0xACE1;
    uint8_t bit()
    {
        uint8_t b = (state ^ (state >> 2) ^ (state >> 3) ^ (state >> 5)) & 1;
        state = (state >> 1) | (b << 15);
        return b;
    }
    uint8_t byte()
    {
        uint8_t v = 0;
        for (int i = 0; i < 8; i++)
            v = (v << 1) | bit();
        return v;
    }
};

static void makeGoldenInputs(Lfsr& lfsr, codecFrame_t codec[4],
                             proto_t proto[4], vc_t vc[4])
{
    for (int f = 0; f < 4; f++)
        for (size_t i = 0; i < codecFrame_t{}.size(); i++)
            codec[f][i] = lfsr.byte();
    for (int f = 0; f < 4; f++)
        for (size_t i = 0; i < proto_t{}.size(); i++)
            proto[f][i] = lfsr.byte();
    for (int f = 0; f < 4; f++)
        for (size_t i = 0; i < vc_t{}.size(); i++)
            vc[f][i] = lfsr.bit();
}

/*
 * Wire-format facts the round trips must respect:
 *  - only 52 codec2 bits cross the wire, so the low nibble of the
 *    seventh byte never does (the reference deframer zeroes it);
 *  - when varicode bits are sent, they replace protocol bits 18 and
 *    19 (frame positions 90/91), and the deframer reports them there
 *    inside the extracted protocol byte.
 */
static bool codecWireEqual(const codecFrame_t& a, const codecFrame_t& b)
{
    return memcmp(a.data(), b.data(), 6) == 0
        && ((a[6] & 0xF0) == (b[6] & 0xF0));
}

static proto_t protoWireExpected(const proto_t& proto, const vc_t& vc)
{
    proto_t expected = proto;
    expected[2] = (uint8_t)((proto[2] & 0xC0) | (vc[0] << 5) | (vc[1] << 4));
    return expected;
}

TEST_CASE("FDV framing matches the reference golden vectors")
{
    Lfsr lfsr;
    codecFrame_t codec[4];
    proto_t proto[4];
    vc_t vc[4];
    makeGoldenInputs(lfsr, codec, proto, vc);

    /* The generator used the same LFSR stream */
    CHECK(memcmp(codec, goldCodec2In, sizeof(codec)) == 0);
    CHECK(memcmp(proto, goldProtoIn, sizeof(proto)) == 0);
    CHECK(memcmp(vc, goldVcIn, sizeof(vc)) == 0);

    const uint8_t *golds[4] = { goldFrameV0, goldFrameV1, goldFrameV2,
                                goldFrameV3 };
    frame_t frame;
    for (int f = 0; f < 4; f++)
    {
        FrameEncoder::buildVoiceFrame(codec[f], &proto[f], &vc[f], frame);
        CHECK(memcmp(frame.data(), golds[f], FRAME_BITS) == 0);
    }

    SECTION("no side channels keeps the blank frame defaults")
    {
        FrameEncoder::buildVoiceFrame(codec[0], nullptr, nullptr, frame);
        CHECK(memcmp(frame.data(), goldFrameNoSide, FRAME_BITS) == 0);
    }
}

TEST_CASE("FDV deframer round trips voice frames")
{
    Lfsr lfsr;
    codecFrame_t codec[4];
    proto_t proto[4];
    vc_t vc[4];
    makeGoldenInputs(lfsr, codec, proto, vc);

    FrameDecoder decoder;
    frame_t frame;

    bool syncedAny = false;
    for (int f = 0; f < 4; f++)
    {
        FrameEncoder::buildVoiceFrame(codec[f], &proto[f], &vc[f], frame);
        DecodeResult r = decoder.feed(frame);
        if (f >= 1)
            syncedAny = syncedAny || decoder.synchronized();
        REQUIRE(r.type == FrameType::VOICE);
        if (r.extracted && decoder.synchronized())
        {
            CHECK(codecWireEqual(decoder.getCodec2(), codec[f]));
            CHECK(decoder.getProto() == protoWireExpected(proto[f], vc[f]));
            CHECK(decoder.getVc() == vc[f]);
        }
    }
    CHECK(syncedAny);
    CHECK(decoder.synchronized());
}

TEST_CASE("FDV deframer survives inverted polarity")
{
    Lfsr lfsr;
    codecFrame_t codec[4];
    proto_t proto[4];
    vc_t vc[4];
    makeGoldenInputs(lfsr, codec, proto, vc);

    FrameDecoder decoder;
    frame_t frame;
    for (int f = 0; f < 4; f++)
    {
        FrameEncoder::buildVoiceFrame(codec[f], &proto[f], &vc[f], frame);
        for (size_t i = 0; i < FRAME_BITS; i++)
            frame[i] ^= 1;
        DecodeResult r = decoder.feed(frame);
        if (r.extracted && decoder.synchronized())
            CHECK(codecWireEqual(decoder.getCodec2(), codec[f]));
    }
    CHECK(decoder.synchronized());
}

TEST_CASE("FDV deframer round trips data frames")
{
    DataFrame tx;
    Lfsr lfsr;
    for (size_t i = 0; i < tx.data.size(); i++)
        tx.data[i] = lfsr.byte();
    tx.fromBit = true;
    tx.bcastBit = false;
    tx.endBits = 0xA;

    FrameDecoder decoder;
    frame_t frame;
    FrameEncoder::buildDataFrame(tx, frame);

    for (int f = 0; f < 3; f++)
    {
        DecodeResult r = decoder.feed(frame);
        if (r.extracted)
        {
            REQUIRE(r.type == FrameType::DATA);
            const DataFrame& rx = decoder.getDataFrame();
            CHECK(rx.data == tx.data);
            CHECK(rx.fromBit == tx.fromBit);
            CHECK(rx.bcastBit == tx.bcastBit);
            CHECK(rx.endBits == tx.endBits);
        }
    }
}

TEST_CASE("FDV deframer holds sync through UW bit errors and drops after misses")
{
    Lfsr lfsr;
    codecFrame_t codec[4];
    proto_t proto[4];
    vc_t vc[4];
    makeGoldenInputs(lfsr, codec, proto, vc);

    FrameDecoder decoder;
    frame_t frame;

    /* Acquire sync */
    FrameEncoder::buildVoiceFrame(codec[0], &proto[0], &vc[0], frame);
    decoder.feed(frame);
    REQUIRE(decoder.synchronized());

    /* Three UW bit errors still count as a valid UW (sync tolerance) */
    frame_t damaged = frame;
    damaged[OFFSET_UW + 1] ^= 1;
    damaged[OFFSET_UW + 5] ^= 1;
    damaged[OFFSET_UW + 9] ^= 1;
    decoder.feed(damaged);
    CHECK(decoder.synchronized());

    /* Garbage without any UW: after UW_MISS_TOL + 1 missed frames the
     * deframer must drop sync */
    frame_t junk;
    for (size_t i = 0; i < FRAME_BITS; i++)
        junk[i] = 0;
    for (int f = 0; f < UW_MISS_TOL + 1; f++)
        decoder.feed(junk);
    CHECK_FALSE(decoder.synchronized());
}
