/*
 * SPDX-FileCopyrightText: Copyright 2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef SLATE_FRAMEENCODER_H
#define SLATE_FRAMEENCODER_H

#include "protocols/Slate/Datatypes.hpp"
#include "protocols/Slate/Constants.hpp"
#include <cstdint>
#include <cstddef>
#include <string>

#ifndef __cplusplus
#error This header is C++ only!
#endif

namespace Slate
{

/**
 * SLATE frame builder: unique word + RS(22,16) codeword packed into
 * the 192-bit frame, plus payload helpers.
 */
class FrameEncoder
{
public:

    /**
     * Build a frame.
     *
     * @param type: payload type, selects the unique word.
     * @param inverted: when true the inverted unique word is used and
     *      the codeword bytes are complemented (spec 4.1).
     * @param payload: 16-byte payload.
     * @param bits: output 192 unpacked bits, MSB first.
     */
    static void buildFrame(FrameType type, bool inverted,
                           const payload_t& payload, frameBits_t& bits);

    /**
     * Build a text payload: UTF-8 bytes, NUL padded to 16.
     */
    static payload_t buildTextPayload(const std::string& text);
};

}  // namespace Slate

#endif  // SLATE_FRAMEENCODER_H
