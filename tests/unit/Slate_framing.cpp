/*
 * SPDX-FileCopyrightText: Copyright 2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/*
 * SLATE framing: RS(22,16) goldens from the reference codec
 * (SLATE-Protocol/c/rs.c, via scripts/slate_rs_goldens.c), frame
 * assembly, and FEC-validated sync with error correction.
 */

#include <catch2/catch_test_macros.hpp>
#include <cstring>
#include <vector>
#include "protocols/Slate/Constants.hpp"
#include "protocols/Slate/Datatypes.hpp"
#include "protocols/Slate/ReedSolomon.hpp"
#include "protocols/Slate/FrameEncoder.hpp"
#include "protocols/Slate/FrameDecoder.hpp"

#include "Slate_goldens.inc"

using namespace Slate;

TEST_CASE("SLATE RS matches the reference goldens")
{
    payload_t msg;
    memcpy(msg.data(), goldRsMsg, sizeof(msg));

    codeword_t cw;
    ReedSolomon::encode(msg, cw);
    CHECK(memcmp(cw.data(), goldRsCw, DATA_B) == 0);

    /* Three byte errors: corrected, positions reported */
    codeword_t recv;
    memcpy(recv.data(), goldRsRecv3, DATA_B);
    std::array< int, 6 > errata = {};
    int n = ReedSolomon::decode(recv, errata);
    REQUIRE(n == goldRs3Errs);
    for (int i = 0; i < n; i++)
        CHECK(errata[i] == goldRs3Pos[i]);
    CHECK(memcmp(recv.data(), goldRs3Fixed, PAYLOAD_B) == 0);

    /* Four byte errors: uncorrectable */
    memcpy(recv.data(), goldRsCw, DATA_B);
    recv[0] ^= 0x11;
    recv[5] ^= 0x22;
    recv[10] ^= 0x33;
    recv[21] ^= 0x44;
    CHECK(ReedSolomon::decode(recv, errata) == -1);

    /* All-zero payload is a legal codeword */
    payload_t zero = {};
    ReedSolomon::encode(zero, cw);
    CHECK(memcmp(cw.data(), goldRsZeroCw, DATA_B) == 0);
}

TEST_CASE("SLATE frame assembly and deframe round trip")
{
    payload_t payload;
    memcpy(payload.data(), goldRsMsg, sizeof(payload));

    frameBits_t bits;
    FrameEncoder::buildFrame(FrameType::TEXT, false, payload, bits);

    /* Unique word in the first 16 bits, MSB first */
    uint16_t uw = 0;
    for (size_t b = 0; b < UW_BITS; b++)
        uw = (uint16_t)((uw << 1) | bits[b]);
    CHECK(uw == UW_TEXT_N);

    /* Codeword follows */
    uint16_t uwV = 0;
    frameBits_t invBits;
    FrameEncoder::buildFrame(FrameType::TEXT, true, payload, invBits);
    for (size_t b = 0; b < UW_BITS; b++)
        uwV = (uint16_t)((uwV << 1) | invBits[b]);
    CHECK(uwV == UW_TEXT_I);

    /* Round trip with leading garbage: findFrame must lock on */
    std::vector< uint8_t > stream(40, 0);
    stream.insert(stream.end(), bits.begin(), bits.end());
    stream.insert(stream.end(), 20, 1);

    DecodedFrame frame;
    size_t end = 0;
    REQUIRE(FrameDecoder::findFrame(stream.data(), stream.size(), 0, end,
                                    frame));
    CHECK(frame.type == FrameType::TEXT);
    CHECK_FALSE(frame.inverted);
    CHECK(frame.nErr == 0);
    CHECK(memcmp(frame.payload.data(), goldRsMsg, PAYLOAD_B) == 0);
    CHECK(end == 40 + FRAME_BITS);
}

TEST_CASE("SLATE deframer corrects byte errors and rejects dead frames")
{
    payload_t payload;
    memcpy(payload.data(), goldRsMsg, sizeof(payload));

    for (int nErr = 1; nErr <= 3; nErr++)
    {
        frameBits_t bits;
        FrameEncoder::buildFrame(FrameType::VOICE, false, payload, bits);

        /* Corrupt nErr distinct bytes inside the codeword region */
        for (int e = 0; e < nErr; e++)
        {
            size_t byteIdx = UW_BITS / 8 + 3 + e * 5;
            for (size_t b = 0; b < 8; b++)
                bits[byteIdx * 8 + b] ^= 1;
        }

        DecodedFrame frame;
        size_t end;
        REQUIRE(FrameDecoder::findFrame(bits.data(), bits.size(), 0, end,
                                        frame));
        CHECK(frame.nErr == nErr);
        CHECK(memcmp(frame.payload.data(), goldRsMsg, PAYLOAD_B) == 0);
    }

    /* Four byte errors: dead codeword behind an exact UW - the frame
     * is skipped wholesale, no further frame found */
    frameBits_t bits;
    FrameEncoder::buildFrame(FrameType::VOICE, false, payload, bits);
    for (int e = 0; e < 4; e++)
    {
        size_t byteIdx = 2 + e * 4;
        for (size_t b = 0; b < 8; b++)
            bits[byteIdx * 8 + b] ^= 1;
    }

    DecodedFrame frame;
    size_t end;
    CHECK_FALSE(FrameDecoder::findFrame(bits.data(), bits.size(), 0, end,
                                         frame));
}
