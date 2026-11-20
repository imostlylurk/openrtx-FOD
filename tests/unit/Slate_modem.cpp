/*
 * SPDX-FileCopyrightText: Copyright 2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/*
 * SLATE modem: modulation pinned int16-exact to the reference
 * encoder's WAV output (SLATE-Protocol/c/slate_audio.c), then burst
 * loop backs through the block demodulator - clean, audio-polarity
 * inverted, reference-encoded inverted transmission, and additive
 * noise.
 */

#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstring>
#include <random>
#include <vector>
#include "protocols/Slate/Constants.hpp"
#include "protocols/Slate/Datatypes.hpp"
#include "protocols/Slate/Modulator.hpp"
#include "protocols/Slate/Demodulator.hpp"
#include "protocols/Slate/FrameEncoder.hpp"
#include "protocols/Slate/FrameDecoder.hpp"

#include "Slate_goldens.inc"

using namespace Slate;

static const size_t FRAME_SAMPLES = FRAME_BITS * SAMPLES_PER_BIT;
static const size_t TONE_PREAMBLE = PREAMBLE_MS * SAMPLE_RATE / 1000;
static const size_t TONE_GAP = GAP_MS * SAMPLE_RATE / 1000;

static payload_t textPayload()
{
    return FrameEncoder::buildTextPayload("Hello, SLATE!");
}

static payload_t voicePayload()
{
    payload_t p;
    memcpy(p.data(), goldRsMsg, sizeof(p));
    return p;
}

static std::vector< float > toFloat(const int16_t *s, size_t n)
{
    std::vector< float > f(n);
    for (size_t i = 0; i < n; i++)
        f[i] = (float)s[i] / 32767.0f;
    return f;
}

TEST_CASE("SLATE modulator matches the reference WAV output")
{
    Modulator mod;
    std::vector< int16_t > audio(TONE_PREAMBLE + FRAME_SAMPLES);
    frameBits_t bits;

    /* Text frame, normal polarity */
    FrameEncoder::buildFrame(FrameType::TEXT, false, textPayload(), bits);
    size_t n = mod.sendTone(PREAMBLE_MS, audio.data());
    n += mod.sendFrame(bits, audio.data() + n);
    REQUIRE(n == 11040);
    CHECK(memcmp(audio.data(), goldWavText, n * sizeof(int16_t)) == 0);

    /* Text frame, inverted */
    mod.reset();
    FrameEncoder::buildFrame(FrameType::TEXT, true, textPayload(), bits);
    n = mod.sendTone(PREAMBLE_MS, audio.data());
    n += mod.sendFrame(bits, audio.data() + n);
    CHECK(memcmp(audio.data(), goldWavTextInv, n * sizeof(int16_t)) == 0);

    /* Voice frame */
    mod.reset();
    FrameEncoder::buildFrame(FrameType::VOICE, false, voicePayload(), bits);
    n = mod.sendTone(PREAMBLE_MS, audio.data());
    n += mod.sendFrame(bits, audio.data() + n);
    CHECK(memcmp(audio.data(), goldWavVoice, n * sizeof(int16_t)) == 0);
}

static size_t buildBurst(const payload_t& p0, const payload_t& p1,
                         const payload_t& p2, std::vector< int16_t >& audio)
{
    Modulator mod;
    frameBits_t bits;
    audio.clear();

    FrameEncoder::buildFrame(FrameType::TEXT, false, p0, bits);
    audio.resize(audio.size() + TONE_PREAMBLE + FRAME_SAMPLES);
    mod.sendTone(PREAMBLE_MS, audio.data());
    mod.sendFrame(bits, audio.data() + TONE_PREAMBLE);

    for (const auto *p : { &p1, &p2 })
    {
        size_t base = audio.size();
        audio.resize(base + TONE_GAP + FRAME_SAMPLES);
        FrameEncoder::buildFrame(FrameType::VOICE, false, *p, bits);
        mod.sendTone(GAP_MS, audio.data() + base);
        mod.sendFrame(bits, audio.data() + base + TONE_GAP);
    }

    return audio.size();
}

TEST_CASE("SLATE clean burst loop back")
{
    const payload_t payloads[3] = { textPayload(), voicePayload(),
                                    voicePayload() };

    std::vector< int16_t > audio;
    buildBurst(payloads[0], payloads[1], payloads[2], audio);

    std::vector< float > floats = toFloat(audio.data(), audio.size());
    DecodedFrame frames[4];
    size_t nf = Demodulator::demodulate(floats.data(), floats.size(),
                                        frames, 4);

    REQUIRE(nf == 3);
    for (size_t f = 0; f < 3; f++)
    {
        CHECK(frames[f].valid);
        CHECK(frames[f].nErr == 0);
        CHECK(frames[f].payload == payloads[f]);
    }
    CHECK(frames[0].type == FrameType::TEXT);
    CHECK(frames[1].type == FrameType::VOICE);
}

TEST_CASE("SLATE demodulator decodes the reference inverted WAV")
{
    std::vector< float > floats =
        toFloat(goldWavTextInv, sizeof(goldWavText) / sizeof(int16_t));

    DecodedFrame frames[2];
    size_t nf = Demodulator::demodulate(floats.data(), floats.size(),
                                        frames, 2);
    REQUIRE(nf == 1);
    CHECK(frames[0].type == FrameType::TEXT);
    CHECK(frames[0].inverted);
    CHECK(frames[0].nErr == 0);
    CHECK(frames[0].payload == textPayload());
}

TEST_CASE("SLATE demodulator is blind to audio polarity")
{
    std::vector< float > floats =
        toFloat(goldWavText, sizeof(goldWavText) / sizeof(int16_t));
    for (float& v : floats)
        v = -v;

    DecodedFrame frames[2];
    size_t nf = Demodulator::demodulate(floats.data(), floats.size(),
                                        frames, 2);
    REQUIRE(nf == 1);
    CHECK(frames[0].nErr == 0);
    CHECK(frames[0].payload == textPayload());
}

TEST_CASE("SLATE demodulator decodes a tone-swapped channel")
{
    /* A channel that inverts the tone pair (e.g. a polarity-flipping
     * audio chain ahead of a correlation-based tone detector)
     * complements every Manchester bit: the receiver must lock on the
     * inverted unique word and un-invert the codeword. With the
     * corrected UW_TEXT_I this now works for text too - the draft's
     * 0x085C could never lock. */
    Modulator mod;
    frameBits_t bits, invBits;
    FrameEncoder::buildFrame(FrameType::TEXT, false, textPayload(), bits);
    for (size_t i = 0; i < bits.size(); i++)
        invBits[i] = bits[i] ^ 1;

    std::vector< int16_t > audio(TONE_PREAMBLE + FRAME_SAMPLES);
    mod.sendTone(PREAMBLE_MS, audio.data());
    mod.sendFrame(invBits, audio.data() + TONE_PREAMBLE);

    std::vector< float > floats = toFloat(audio.data(), audio.size());
    DecodedFrame frames[2];
    size_t nf = Demodulator::demodulate(floats.data(), floats.size(),
                                        frames, 2);
    REQUIRE(nf == 1);
    CHECK(frames[0].type == FrameType::TEXT);
    CHECK(frames[0].inverted);
    CHECK(frames[0].payload == textPayload());

    /* Same for a voice frame */
    FrameEncoder::buildFrame(FrameType::VOICE, false, voicePayload(), bits);
    for (size_t i = 0; i < bits.size(); i++)
        invBits[i] = bits[i] ^ 1;

    mod.reset();
    mod.sendTone(PREAMBLE_MS, audio.data());
    mod.sendFrame(invBits, audio.data() + TONE_PREAMBLE);
    floats = toFloat(audio.data(), audio.size());
    nf = Demodulator::demodulate(floats.data(), floats.size(), frames, 2);
    REQUIRE(nf == 1);
    CHECK(frames[0].type == FrameType::VOICE);
    CHECK(frames[0].inverted);
    CHECK(frames[0].payload == voicePayload());
}

TEST_CASE("SLATE burst loop back in additive noise")
{
    const payload_t payloads[3] = { textPayload(), voicePayload(),
                                    voicePayload() };

    std::vector< int16_t > audio;
    buildBurst(payloads[0], payloads[1], payloads[2], audio);
    std::vector< float > floats = toFloat(audio.data(), audio.size());

    /* sigma 0.05 against +-0.75 symbols: fully clean at the OpenRTX
     * demodulator's measured calibration (clean through 0.05,
     * RS-corrected around 0.08, cliff by 0.10-0.15 - the reference
     * burst demod clean <= 0.02, RS-corrected 0.03-0.05, dead by
     * 0.1: the half-bit integration of clamped discriminator values
     * buys roughly 8 dB) */
    std::mt19937 rng(7);
    std::normal_distribution< float > n(0.0f, 0.05f);
    for (float& v : floats)
        v += n(rng);

    DecodedFrame frames[4];
    size_t nf = Demodulator::demodulate(floats.data(), floats.size(),
                                        frames, 4);
    REQUIRE(nf == 3);
    for (size_t f = 0; f < 3; f++)
    {
        CHECK(frames[f].valid);
        CHECK(frames[f].payload == payloads[f]);
        CHECK(frames[f].nErr <= 3);
    }
}
