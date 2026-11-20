/*
 * SPDX-FileCopyrightText: Copyright 2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Port of the reference SLATE UW scan and FEC-validated frame
 * extraction (SLATE-Protocol/c/slate_audio.c).
 */

#include "protocols/Slate/FrameDecoder.hpp"
#include "protocols/Slate/ReedSolomon.hpp"

#include <cstring>

namespace Slate
{

static const struct
{
    uint16_t val;
    FrameType type;
    bool inverted;
} UW_TABLE[] =
{
    { UW_VOICE_N, FrameType::VOICE, false },
    { UW_VOICE_I, FrameType::VOICE, true  },
    { UW_TEXT_N,  FrameType::TEXT,  false },
    { UW_TEXT_I,  FrameType::TEXT,  true  },
};

static int pop16(uint16_t v)
{
    int c = 0;
    while (v)
    {
        c += v & 1;
        v >>= 1;
    }
    return c;
}

int FrameDecoder::scanForUw(const uint8_t *bits, size_t nBits, size_t start,
                            UwHit& hit)
{
    /* Pass 1: exact */
    for (size_t i = start; i + UW_BITS <= nBits; i++)
    {
        uint16_t val = 0;
        for (size_t b = 0; b < UW_BITS; b++)
            val = (uint16_t)((val << 1) | (bits[i + b] ? 1 : 0));

        for (const auto& e : UW_TABLE)
        {
            if (val == e.val)
            {
                hit.type = e.type;
                hit.inverted = e.inverted;
                hit.fuzzy = false;
                return (int)i;
            }
        }
    }

    /* Pass 2: fuzzy, <= 2 bit errors */
    for (size_t i = start; i + UW_BITS <= nBits; i++)
    {
        uint16_t val = 0;
        for (size_t b = 0; b < UW_BITS; b++)
            val = (uint16_t)((val << 1) | (bits[i + b] ? 1 : 0));

        int bestD = 99;
        int bestIdx = -1;
        for (int e = 0; e < 4; e++)
        {
            int d = pop16((uint16_t)(val ^ UW_TABLE[e].val));
            if (d < bestD)
            {
                bestD = d;
                bestIdx = e;
            }
        }
        if (bestD <= 2)
        {
            hit.type = UW_TABLE[bestIdx].type;
            hit.inverted = UW_TABLE[bestIdx].inverted;
            hit.fuzzy = true;
            return (int)i;
        }
    }

    return -1;
}

bool FrameDecoder::findFrame(const uint8_t *bits, size_t nBits, size_t start,
                             size_t& endOut, DecodedFrame& frame)
{
    size_t pos = start;

    for (;;)
    {
        UwHit hit;
        int off = scanForUw(bits, nBits, pos, hit);
        if (off < 0)
            return false;

        size_t dataStart = (size_t)off + UW_BITS;
        size_t dataEnd = dataStart + DATA_B * 8;
        if (dataEnd > nBits)
            return false;

        codeword_t cw = {};
        for (size_t i = 0; i < DATA_B; i++)
        {
            uint8_t v = 0;
            for (size_t b = 0; b < 8; b++)
                v = (uint8_t)((v << 1) | (bits[dataStart + i * 8 + b] ? 1 : 0));
            cw[i] = hit.inverted ? (uint8_t)(v ^ 0xFF) : v;
        }

        std::array< int, 6 > errata = {};
        int nErr = ReedSolomon::decode(cw, errata);

        if (nErr >= 0)
        {
            frame.type = hit.type;
            frame.inverted = hit.inverted;
            frame.nErr = nErr;
            frame.valid = true;
            for (int i = 0; i < 6; i++)
                frame.errataPos[i] = i < nErr ? errata[i] : 0;
            memcpy(frame.payload.data(), cw.data(), PAYLOAD_B);
            endOut = dataEnd;
            return true;
        }

        /* Exact hit with dead FEC = destroyed frame, skip its body;
         * fuzzy hit = noise, retry from the next bit */
        pos = hit.fuzzy ? (size_t)off + 1 : dataEnd;
    }
}

}  // namespace Slate
