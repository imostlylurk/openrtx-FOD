/*
 * SPDX-FileCopyrightText: Copyright 2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/*
 * FreeDV 2400B modem: golden modulation against the reference
 * fm-me-2fsk modulator, then full frame -> modulator -> channel ->
 * demodulator -> deframer loop backs (clean, polarity inverted,
 * sample-clock offset, additive noise).
 */

#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstring>
#include <random>
#include <vector>
#include "protocols/FreeDV/Constants.hpp"
#include "protocols/FreeDV/Datatypes.hpp"
#include "protocols/FreeDV/Modulator.hpp"
#include "protocols/FreeDV/Demodulator.hpp"
#include "protocols/FreeDV/FrameEncoder.hpp"
#include "protocols/FreeDV/FrameDecoder.hpp"

#include "FDV2400B_goldens.inc"

using namespace FreeDV;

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

static codecFrame_t makeCodecFrame(Lfsr& lfsr)
{
    codecFrame_t c;
    for (size_t i = 0; i < c.size(); i++)
        c[i] = lfsr.byte();
    return c;
}

/* Only 52 codec2 bits cross the wire: compare the payload minus the
 * never-transmitted low nibble of the seventh byte. */
static bool codecWireEqual(const codecFrame_t& a, const codecFrame_t& b)
{
    return memcmp(a.data(), b.data(), 6) == 0
        && ((a[6] & 0xF0) == (b[6] & 0xF0));
}

/*
 * Run a stream of frames through modulate -> channel -> demodulate ->
 * deframe. The channel mutates the sample stream. Returns the number
 * of frames whose codec2 payload survived byte-exact.
 */
static int loopback(size_t nFrames, Lfsr& lfsr,
                    void (*channel)(std::vector< float >&),
                    FrameDecoder& decoder, Modulator& mod,
                    Demodulator& demod, codecFrame_t *txFrames,
                    int *firstLock)
{
    std::vector< float > stream;
    std::vector< codecFrame_t > tx(nFrames);

    for (size_t f = 0; f < nFrames; f++)
    {
        tx[f] = makeCodecFrame(lfsr);
        proto_t proto = { 0x12, 0x34, 0x56 };
        vc_t vc = { 0, 1 };
        frame_t frame;
        FrameEncoder::buildVoiceFrame(tx[f], &proto, &vc, frame);
        std::array< float, FRAME_SAMPLES > baseband;
        mod.sendFrame(frame, baseband.data());
        stream.insert(stream.end(), baseband.begin(), baseband.end());
    }

    channel(stream);

    demod.init();
    decoder.reset();

    size_t pos = 0;
    int clean = 0;
    int frameIdx = 0;
    frame_t rxFrame;
    bool firstSeen = false;
    while (pos + demod.getNin() <= stream.size())
    {
        std::vector< float > chunk(stream.begin() + pos,
                                   stream.begin() + pos + demod.getNin());
        pos += demod.getNin();
        demod.demodulate(chunk.data(), rxFrame);
        DecodeResult r = decoder.feed(rxFrame);
        if (r.extracted && r.type == FrameType::VOICE)
        {
            if (!firstSeen)
            {
                firstSeen = true;
                if (firstLock != nullptr)
                    *firstLock = frameIdx;
            }
            /* Frames decode with a one-frame pipeline delay */
            if (frameIdx > 0)
            {
                size_t expect = (size_t)(frameIdx - 1);
                if (expect < nFrames
                    && codecWireEqual(decoder.getCodec2(), tx[expect]))
                    clean++;
            }
        }
        frameIdx++;
    }

    if (txFrames != nullptr)
        std::copy(tx.begin(), tx.end(), txFrames);
    return clean;
}

static void channelNone(std::vector< float >&)
{
}

static void channelInvert(std::vector< float >& s)
{
    for (float& v : s)
        v = -v;
}

static void channelNoise(std::vector< float >& s)
{
    std::mt19937 rng(42);
    std::normal_distribution< float > n(0.0f, 0.25f);
    for (float& v : s)
        v += n(rng);
}

TEST_CASE("FDV modulator matches the reference golden samples")
{
    Lfsr lfsr;
    codecFrame_t codec[4];
    proto_t proto[4];
    vc_t vc[4];
    for (int f = 0; f < 4; f++)
        for (size_t i = 0; i < codec[f].size(); i++)
            codec[f][i] = lfsr.byte();
    for (int f = 0; f < 4; f++)
        for (size_t i = 0; i < proto[f].size(); i++)
            proto[f][i] = lfsr.byte();
    for (int f = 0; f < 4; f++)
        for (size_t i = 0; i < vc[f].size(); i++)
            vc[f][i] = lfsr.bit();

    frame_t frame;
    FrameEncoder::buildVoiceFrame(codec[0], &proto[0], &vc[0], frame);
    REQUIRE(memcmp(frame.data(), goldFrameV0, FRAME_BITS) == 0);

    Modulator mod;
    std::array< float, FRAME_SAMPLES > baseband;
    mod.sendFrame(frame, baseband.data());
    for (size_t i = 0; i < FRAME_SAMPLES; i++)
        CHECK(baseband[i] == goldModFrame0[i]);
}

TEST_CASE("FDV clean loop back decodes every frame")
{
    Lfsr lfsr;
    Modulator mod;
    Demodulator demod;
    FrameDecoder decoder;
    int firstLock = -1;
    int clean = loopback(60, lfsr, channelNone, decoder, mod, demod,
                         nullptr, &firstLock);
    CHECK(decoder.synchronized());
    CHECK(firstLock <= 2);
    /* Allow the very first frame to be consumed by acquisition */
    CHECK(clean >= 58);
}

TEST_CASE("FDV loop back survives polarity inversion")
{
    Lfsr lfsr;
    Modulator mod;
    Demodulator demod;
    FrameDecoder decoder;
    int clean = loopback(60, lfsr, channelInvert, decoder, mod, demod,
                         nullptr, nullptr);
    CHECK(decoder.synchronized());
    CHECK(clean >= 58);
}

TEST_CASE("FDV loop back tolerates a sample clock offset")
{
    /* Drop one sample per frame: about 520 ppm, inside the +-Ts/2
     * adaptation range of the demodulator block length */
    Lfsr lfsr;
    Modulator mod;
    Demodulator demod;
    FrameDecoder decoder;

    auto dropChannel = [](std::vector< float >& s)
    {
        std::vector< float > out;
        out.reserve(s.size());
        size_t i = 0;
        while (i < s.size())
        {
            size_t frameEnd = std::min(i + FRAME_SAMPLES, s.size());
            /* Drop the last sample of each frame period */
            out.insert(out.end(), s.begin() + i,
                       s.begin() + frameEnd - 1);
            i = frameEnd;
        }
        s.swap(out);
    };

    std::vector< codecFrame_t > tx(60);
    int clean = 0;

    std::vector< float > stream;
    for (size_t f = 0; f < 60; f++)
    {
        tx[f] = makeCodecFrame(lfsr);
        proto_t proto = { 0xAA, 0x55, 0x0F };
        vc_t vc = { 1, 0 };
        frame_t frame;
        FrameEncoder::buildVoiceFrame(tx[f], &proto, &vc, frame);
        std::array< float, FRAME_SAMPLES > baseband;
        mod.sendFrame(frame, baseband.data());
        stream.insert(stream.end(), baseband.begin(), baseband.end());
    }
    dropChannel(stream);

    demod.init();
    decoder.reset();
    size_t pos = 0;
    int frameIdx = 0;
    frame_t rxFrame;
    while (pos + demod.getNin() <= stream.size())
    {
        std::vector< float > chunk(stream.begin() + pos,
                                   stream.begin() + pos + demod.getNin());
        pos += demod.getNin();
        demod.demodulate(chunk.data(), rxFrame);
        DecodeResult r = decoder.feed(rxFrame);
        if (r.extracted && r.type == FrameType::VOICE && frameIdx > 0)
        {
            size_t expect = (size_t)(frameIdx - 1);
            if (expect < tx.size() && codecWireEqual(decoder.getCodec2(), tx[expect]))
                clean++;
        }
        frameIdx++;
    }

    CHECK(decoder.synchronized());
    /* Clock adaptation keeps the majority of frames; the interface is
     * the UW-timed deframer, so bit slips cost whole frames only
     * while re-locking */
    CHECK(clean >= 50);
}

TEST_CASE("FDV loop back in additive noise")
{
    Lfsr lfsr;
    Modulator mod;
    Demodulator demod;
    FrameDecoder decoder;
    int clean = loopback(60, lfsr, channelNoise, decoder, mod, demod,
                         nullptr, nullptr);
    /* sigma 0.25 against +-1 symbols: strong SNR, expect the vast
     * majority of unprotected 52-bit payloads to survive */
    CHECK(decoder.synchronized());
    CHECK(clean >= 50);
    CHECK(std::isfinite(demod.getSnrEst()));
}
