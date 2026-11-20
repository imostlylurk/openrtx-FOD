/*
 * SPDX-FileCopyrightText: Copyright 2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/*
 * FreeDV 2400B varicode side channel: golden bit vectors from the
 * reference codec2 varicode.c (code table 1) and stream round trips.
 */

#include <catch2/catch_test_macros.hpp>
#include <cstring>
#include <string>
#include "protocols/FreeDV/Varicode.hpp"

#include "FDV2400B_goldens.inc"

using namespace FreeDV;

TEST_CASE("FDV varicode matches the reference goldens")
{
    const unsigned lens[3] = { goldVaricodeLen0, goldVaricodeLen1,
                               goldVaricodeLen2 };
    const uint8_t *golds[3] = { goldVaricodeBits0, goldVaricodeBits1,
                                goldVaricodeBits2 };
    const char chars[3] = { 'H', 'i', '!' };

    for (int c = 0; c < 3; c++)
    {
        uint8_t bits[Varicode::MAX_BITS];
        size_t n = Varicode::encode(chars[c], bits);
        REQUIRE(n == lens[c]);
        CHECK(memcmp(bits, golds[c], n) == 0);
    }
}

TEST_CASE("FDV varicode round trips a string bit by bit")
{
    const std::string msg = "CQ CQ TEST 123";

    std::vector< uint8_t > stream;
    for (char c : msg)
    {
        uint8_t bits[Varicode::MAX_BITS];
        size_t n = Varicode::encode(c, bits);
        stream.insert(stream.end(), bits, bits + n);
    }

    Varicode decoder;
    std::string out;
    for (uint8_t b : stream)
    {
        char c;
        if (decoder.decode(b, c))
            out.push_back(c);
    }

    CHECK(out == msg);
}

TEST_CASE("FDV varicode idles on zeros")
{
    Varicode decoder;
    char c;
    for (int i = 0; i < 100; i++)
        CHECK_FALSE(decoder.decode(0, c));
}
