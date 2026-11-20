/*
 * SPDX-FileCopyrightText: Copyright 2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "protocols/Slate/FrameEncoder.hpp"
#include "protocols/Slate/ReedSolomon.hpp"

#include <cstring>

namespace Slate
{

void FrameEncoder::buildFrame(FrameType type, bool inverted,
                              const payload_t& payload, frameBits_t& bits)
{
    uint16_t uw;
    if (type == FrameType::VOICE)
        uw = inverted ? UW_VOICE_I : UW_VOICE_N;
    else
        uw = inverted ? UW_TEXT_I : UW_TEXT_N;

    codeword_t cw;
    ReedSolomon::encode(payload, cw);
    if (inverted)
        for (size_t i = 0; i < cw.size(); i++)
            cw[i] ^= 0xFF;

    size_t bp = 0;
    for (int b = 15; b >= 0; b--)
        bits[bp++] = (uw >> b) & 1;
    for (size_t i = 0; i < cw.size(); i++)
        for (int b = 7; b >= 0; b--)
            bits[bp++] = (cw[i] >> b) & 1;
}

payload_t FrameEncoder::buildTextPayload(const std::string& text)
{
    payload_t payload = {};
    size_t n = text.size() < payload.size() ? text.size() : payload.size();
    memcpy(payload.data(), text.data(), n);
    return payload;
}

}  // namespace Slate
