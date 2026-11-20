/*
 * SPDX-FileCopyrightText: Copyright 2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Port of the "VHF frame A" framer (codec2 freedv_vhf_framing.c,
 * Brady O'Brien / David Rowe, LGPL-2.1).
 */

#include "protocols/FreeDV/FrameEncoder.hpp"

#include <cstring>

namespace FreeDV
{

/* Single bit out of an MSB-first packed byte array */
static inline uint8_t unpackBit(const uint8_t *bytes, size_t bitIndex)
{
    return (bytes[bitIndex >> 3] >> (7 - (bitIndex & 0x7))) & 0x1;
}

void FrameEncoder::buildVoiceFrame(const codecFrame_t& codec2,
                                   const proto_t *proto,
                                   const vc_t *vc,
                                   frame_t& frame)
{
    frame = BLANK_FRAME;

    if (proto != nullptr)
    {
        size_t ibit = 0;
        for (size_t i = OFFSET_PROTO_1; i < OFFSET_PROTO_1 + 12; i++)
            frame[i] = unpackBit(proto->data(), ibit++);
        for (size_t i = OFFSET_PROTO_2; i < OFFSET_PROTO_2 + 8; i++)
            frame[i] = unpackBit(proto->data(), ibit++);
    }

    if (vc != nullptr)
    {
        frame[OFFSET_VC + 0] = (*vc)[0];
        frame[OFFSET_VC + 1] = (*vc)[1];
    }

    size_t ibit = 0;
    for (size_t i = OFFSET_VOICE_1; i < OFFSET_VOICE_1 + 24; i++)
        frame[i] = unpackBit(codec2.data(), ibit++);
    for (size_t i = OFFSET_VOICE_2; i < OFFSET_VOICE_2 + 28; i++)
        frame[i] = unpackBit(codec2.data(), ibit++);
}

void FrameEncoder::buildDataFrame(const DataFrame& data, frame_t& frame)
{
    frame = BLANK_FRAME;

    /* Data unique word replaces the voice UW */
    for (size_t i = 0; i < UW_BITS; i++)
        frame[OFFSET_UW + i] = UW_DATA[i];

    frame[OFFSET_PROTO_1 + 0] = data.fromBit ? 1 : 0;
    frame[OFFSET_PROTO_1 + 1] = data.bcastBit ? 1 : 0;
    frame[OFFSET_PROTO_1 + 2] = 0;  // unused
    frame[OFFSET_PROTO_1 + 3] = 0;  // unused

    size_t ibit = 0;
    for (size_t i = OFFSET_PROTO_1 + 4; i < OFFSET_UW; i++)
        frame[i] = unpackBit(data.data.data(), ibit++);
    for (size_t i = OFFSET_VOICE_2; i < OFFSET_VC + 2; i++)
        frame[i] = unpackBit(data.data.data(), ibit++);

    for (size_t i = 0; i < 4; i++)
        frame[OFFSET_VC + 2 + i] = (data.endBits >> (3 - i)) & 0x1;
}

}  // namespace FreeDV
