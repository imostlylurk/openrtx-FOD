/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Pins the FOD build's IMBE encoder to the engine's golden bitstreams
 * for both analysis modes. Independent of the p25_imbe_enhanced build
 * option: the mode is selected through the same imbe2_encoder_set_enh()
 * call the firmware makes, so a green run proves the option toggle
 * cannot silently change bit-exactness.
 */

#include <catch2/catch_test_macros.hpp>

#include <stdio.h>
#include <string.h>

#include "imbe2.h"

#ifndef P25_IMBE_TESTDATA
#define P25_IMBE_TESTDATA "."
#endif

#define N_FRAMES_MAX 60
#define FRAME_SAMPLES 160
#define FRAME_BYTES 11

static const char *const corpora[] = {
    "burst_tone", "harm_sweep", "mixed", "noise_full", "noise_half",
    "silence",    "speech",     "speech_de", "speech_like", "tone_full"};

static size_t readAll(unsigned char *dst, size_t max, const char *path)
{
    FILE *f = fopen(path, "rb");
    if (f == NULL)
        return 0;
    size_t n = fread(dst, 1, max, f);
    fclose(f);
    return n;
}

static void encodeFile(const char *dir, const char *corpus, int enh,
                       const char *goldenSuffix, size_t maxFrames)
{
    static unsigned char encState[16384];
    REQUIRE(imbe2_encoder_state_size() <= (int)sizeof(encState));

    char path[512];
    static unsigned char pcm[FRAME_SAMPLES * 2 * N_FRAMES_MAX];
    snprintf(path, sizeof(path), "%s/%s.raw", dir, corpus);
    size_t pcmBytes = readAll(pcm, sizeof(pcm), path);

    static unsigned char golden[N_FRAMES_MAX * FRAME_BYTES];
    snprintf(path, sizeof(path), "%s/golden_%s_%s.frames", dir, corpus,
             goldenSuffix);
    size_t goldenBytes = readAll(golden, sizeof(golden), path);
    REQUIRE(goldenBytes > 0);

    // Corpora vary in length; encode exactly the golden frame count and
    // demand enough input samples to cover it.
    size_t nFrames = goldenBytes / FRAME_BYTES;
    REQUIRE(nFrames <= maxFrames);
    REQUIRE(pcmBytes >= nFrames * FRAME_SAMPLES * 2);

    imbe2_encoder_init(encState);
    imbe2_encoder_set_enh(encState, enh);

    for (size_t i = 0; i < nFrames; i++) {
        unsigned char bits[FRAME_BYTES];
        imbe2_encode(encState, bits,
                     reinterpret_cast<const int16_t *>(
                         pcm + i * FRAME_SAMPLES * 2));
        INFO("corpus " << corpus << " enh " << enh << " frame " << i);
        REQUIRE(memcmp(bits, golden + i * FRAME_BYTES, FRAME_BYTES) == 0);
    }
}

TEST_CASE("P25 IMBE encoder matches golden bitstreams, reference mode",
          "[p25][vocoder]")
{
    for (const char *c : corpora) encodeFile(P25_IMBE_TESTDATA, c, 0, "enc",
                                             N_FRAMES_MAX);
}

TEST_CASE("P25 IMBE encoder matches golden bitstreams, enhanced mode",
          "[p25][vocoder]")
{
    for (const char *c : corpora)
        encodeFile(P25_IMBE_TESTDATA, c, 1, "encenh", N_FRAMES_MAX);
}

TEST_CASE("P25 IMBE enhanced mode changes frames without corrupting them",
          "[p25][vocoder]")
{
    // Same input must produce at least one differing frame on voiced
    // material (the analysis differs) yet both streams must decode
    // through the standard decoder without silence collapse.
    static unsigned char encState[16384], decState[16384];
    static unsigned char pcm[FRAME_SAMPLES * 2 * N_FRAMES_MAX];
    char path[512];
    snprintf(path, sizeof(path), "%s/speech.raw", P25_IMBE_TESTDATA);
    REQUIRE(readAll(pcm, sizeof(pcm), path) >= 30 * FRAME_SAMPLES * 2);

    unsigned char a[30][FRAME_BYTES], b[30][FRAME_BYTES];
    imbe2_encoder_init(encState);
    imbe2_encoder_set_enh(encState, 0);
    for (int i = 0; i < 30; i++)
        imbe2_encode(encState, a[i],
                     reinterpret_cast<const int16_t *>(
                         pcm + i * FRAME_SAMPLES * 2));
    imbe2_encoder_init(encState);
    imbe2_encoder_set_enh(encState, 1);
    for (int i = 0; i < 30; i++)
        imbe2_encode(encState, b[i],
                     reinterpret_cast<const int16_t *>(
                         pcm + i * FRAME_SAMPLES * 2));

    bool anyDiff = false;
    for (int i = 0; i < 30; i++)
        if (memcmp(a[i], b[i], FRAME_BYTES) != 0) anyDiff = true;
    REQUIRE(anyDiff);

    double energy[2] = {0, 0};
    for (int mode = 0; mode < 2; mode++) {
        imbe2_decoder_init(decState);
        for (int i = 0; i < 30; i++) {
            int16_t out[FRAME_SAMPLES];
            imbe2_decode(decState, out, mode ? b[i] : a[i]);
            for (int j = 0; j < FRAME_SAMPLES; j++)
                energy[mode] += (double)out[j] * out[j];
        }
    }
    // Both must carry real speech energy; the enhanced stream must not
    // collapse (guard against a wiring bug producing bitstream garbage).
    REQUIRE(energy[0] > 1e8);
    REQUIRE(energy[1] > 1e8);
}
