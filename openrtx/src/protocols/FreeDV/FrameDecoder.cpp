/*
 * SPDX-FileCopyrightText: Copyright 2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Port of the "VHF frame A" deframer (codec2 freedv_vhf_framing.c,
 * Brady O'Brien / David Rowe, LGPL-2.1).
 */

#include "protocols/FreeDV/FrameDecoder.hpp"

#include <cstring>

namespace FreeDV
{

FrameDecoder::FrameDecoder()
{
    reset();
}

void FrameDecoder::reset()
{
    strBits.fill(0);
    invBits.fill(0);
    state = ST_NOSYNC;
    bitPtr = 0;
    lastUw = 0;
    missCnt = 0;
    onInvBits = false;
    berEst = 0.0f;
    totalUwBits = 0;
    totalUwErr = 0;
    codec2.fill(0);
    proto.fill(0);
    vc.fill(0);
    dataFrame = DataFrame();
}

bool FrameDecoder::matchUw(const uint8_t *bits, int tol, int& diffOut,
                           FrameType& type)
{
    const std::array< const uint8_t*, 2 > uw = { UW_VOICE.data(),
                                                 UW_DATA.data() };
    int diff[2] = { 0, 0 };

    for (int i = 0; i < 2; i++)
    {
        size_t ibit = bitPtr + OFFSET_UW;
        if (ibit >= FRAME_BITS)
            ibit -= FRAME_BITS;

        for (size_t iuw = 0; iuw < UW_BITS; iuw++)
        {
            if (bits[ibit] != uw[i][iuw])
                diff[i]++;
            ibit++;
            if (ibit >= FRAME_BITS)
                ibit = 0;
        }
    }

    /* Pick the better matching UW; a tie favours data, as the
     * reference does */
    int r;
    if (diff[0] < diff[1])
    {
        r = (diff[0] <= tol) ? 1 : 0;
        diffOut = diff[0];
        type = FrameType::VOICE;
    }
    else
    {
        r = (diff[1] <= tol) ? 1 : 0;
        diffOut = diff[1];
        type = FrameType::DATA;
    }

    return r != 0;
}

void FrameDecoder::extractVoice(const uint8_t *bits)
{
    codec2.fill(0);
    size_t ibit = 0;

    /* First 24 codec2 bits */
    size_t iframe = bitPtr + OFFSET_VOICE_1;
    if (iframe >= FRAME_BITS)
        iframe -= FRAME_BITS;
    for (; ibit < 24; ibit++)
    {
        codec2[ibit >> 3] |= (bits[iframe] & 0x1) << (7 - (ibit & 0x7));
        iframe++;
        if (iframe >= FRAME_BITS)
            iframe = 0;
    }

    /* Remaining 28 codec2 bits */
    iframe = bitPtr + OFFSET_VOICE_2;
    if (iframe >= FRAME_BITS)
        iframe -= FRAME_BITS;
    for (; ibit < CODEC2_BITS; ibit++)
    {
        codec2[ibit >> 3] |= (bits[iframe] & 0x1) << (7 - (ibit & 0x7));
        iframe++;
        if (iframe >= FRAME_BITS)
            iframe = 0;
    }

    /* Varicode side channel bits */
    iframe = bitPtr + OFFSET_VC;
    if (iframe >= FRAME_BITS)
        iframe -= FRAME_BITS;
    vc[0] = bits[iframe];
    iframe++;
    if (iframe >= FRAME_BITS)
        iframe = 0;
    vc[1] = bits[iframe];

    /* Protocol bits, 12 + 8 */
    proto.fill(0);
    ibit = 0;
    iframe = bitPtr + OFFSET_PROTO_1;
    if (iframe >= FRAME_BITS)
        iframe -= FRAME_BITS;
    for (; ibit < 12; ibit++)
    {
        proto[ibit >> 3] |= (bits[iframe] & 0x1) << (7 - (ibit & 0x7));
        iframe++;
        if (iframe >= FRAME_BITS)
            iframe = 0;
    }

    iframe = bitPtr + OFFSET_PROTO_2;
    if (iframe >= FRAME_BITS)
        iframe -= FRAME_BITS;
    for (; ibit < PROTO_BITS; ibit++)
    {
        proto[ibit >> 3] |= (bits[iframe] & 0x1) << (7 - (ibit & 0x7));
        iframe++;
        if (iframe >= FRAME_BITS)
            iframe = 0;
    }
}

void FrameDecoder::extractData(const uint8_t *bits)
{
    size_t iframe = bitPtr + OFFSET_PROTO_1;
    if (iframe >= FRAME_BITS)
        iframe -= FRAME_BITS;
    dataFrame.fromBit = bits[iframe] != 0;
    iframe++;
    if (iframe >= FRAME_BITS)
        iframe -= FRAME_BITS;
    dataFrame.bcastBit = bits[iframe] != 0;

    dataFrame.data.fill(0);
    size_t ibit = 0;
    iframe = bitPtr + OFFSET_PROTO_1 + 4;
    if (iframe >= FRAME_BITS)
        iframe -= FRAME_BITS;
    for (; ibit < 32; ibit++)
    {
        dataFrame.data[ibit >> 3] |= (bits[iframe] & 0x1) << (7 - (ibit & 0x7));
        iframe++;
        if (iframe >= FRAME_BITS)
            iframe = 0;
    }

    iframe = bitPtr + OFFSET_VOICE_2;
    if (iframe >= FRAME_BITS)
        iframe -= FRAME_BITS;
    for (; ibit < 64; ibit++)
    {
        dataFrame.data[ibit >> 3] |= (bits[iframe] & 0x1) << (7 - (ibit & 0x7));
        iframe++;
        if (iframe >= FRAME_BITS)
            iframe = 0;
    }

    dataFrame.endBits = 0;
    iframe = bitPtr + OFFSET_VC + 2;
    if (iframe >= FRAME_BITS)
        iframe -= FRAME_BITS;
    for (size_t i = 0; i < 4; i++)
    {
        dataFrame.endBits |= (bits[iframe] & 0x1) << (3 - i);
        iframe++;
        if (iframe >= FRAME_BITS)
            iframe = 0;
    }
}

DecodeResult FrameDecoder::feed(const frame_t& bits)
{
    DecodeResult result = { false, FrameType::UNKNOWN };

    for (size_t i = 0; i < FRAME_BITS; i++)
    {
        strBits[bitPtr] = bits[i] & 0x1;
        invBits[bitPtr] = strBits[bitPtr] ? 0 : 1;
        bitPtr++;
        if (bitPtr >= FRAME_BITS)
            bitPtr -= FRAME_BITS;

        int uwDiff = 0;
        FrameType pt = FrameType::VOICE;

        if (state == ST_SYNC)
        {
            lastUw++;

            const uint8_t *payloadBits = onInvBits ? invBits.data()
                                                   : strBits.data();

            if (lastUw == (int)FRAME_BITS)
            {
                lastUw = 0;

                if (!matchUw(payloadBits, UW_SYNC_TOL, uwDiff, pt))
                    missCnt++;
                else
                    missCnt = 0;

                if (missCnt > UW_MISS_TOL)
                    state = ST_NOSYNC;

                result.extracted = true;
                result.type = pt;
                if (pt == FrameType::VOICE)
                    extractVoice(payloadBits);
                else
                    extractData(payloadBits);

                berEst = (0.995f * berEst)
                       + (0.005f * ((float)uwDiff / (float)UW_BITS));
                totalUwBits += UW_BITS;
                totalUwErr += uwDiff;
            }
        }
        else
        {
            /* Try the inverted stream first, then the straight one;
             * the straight one wins when both match (reference order) */
            if (matchUw(invBits.data(), UW_FIRST_TOL, uwDiff, pt))
            {
                state = ST_SYNC;
                lastUw = 0;
                missCnt = 0;
                onInvBits = true;
                result.extracted = true;
                result.type = pt;
                if (pt == FrameType::VOICE)
                    extractVoice(invBits.data());
                else
                    extractData(invBits.data());
                berEst = (0.995f * berEst)
                       + (0.005f * ((float)uwDiff / (float)UW_BITS));
                totalUwBits += UW_BITS;
                totalUwErr += uwDiff;
            }

            if (matchUw(strBits.data(), UW_FIRST_TOL, uwDiff, pt))
            {
                state = ST_SYNC;
                lastUw = 0;
                missCnt = 0;
                onInvBits = false;
                result.extracted = true;
                result.type = pt;
                if (pt == FrameType::VOICE)
                    extractVoice(strBits.data());
                else
                    extractData(strBits.data());
                berEst = (0.995f * berEst)
                       + (0.005f * ((float)uwDiff / (float)UW_BITS));
                totalUwBits += UW_BITS;
                totalUwErr += uwDiff;
            }
        }
    }

    return result;
}

}  // namespace FreeDV
