/*
 * SPDX-FileCopyrightText: Copyright 2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef SLATE_DATATYPES_H
#define SLATE_DATATYPES_H

#include <cstdint>
#include <array>
#include <cstddef>

#ifndef __cplusplus
#error This header is C++ only!
#endif

namespace Slate
{

/**
 * Application payload: 16 bytes, codec2 voice pair or NUL-padded text.
 */
using payload_t = std::array< uint8_t, 16 >;

/**
 * One RS(22,16) codeword: payload followed by 6 parity bytes.
 */
using codeword_t = std::array< uint8_t, 22 >;

/**
 * One 192 bit frame, one unpacked bit (0/1) per element:
 * 16-bit unique word followed by the 22-byte codeword, MSB first.
 */
using frameBits_t = std::array< uint8_t, 192 >;

enum class FrameType : uint8_t
{
    UNKNOWN = 0,    ///< Frame type not yet determined.
    VOICE   = 1,    ///< Voice frame (two codec2 1600 frames).
    TEXT    = 2     ///< Text frame (NUL-padded UTF-8).
};

/**
 * One decoded frame.
 */
struct DecodedFrame
{
    FrameType type = FrameType::UNKNOWN; ///< Payload type.
    bool inverted = false;               ///< Came in on an inverted stream.
    bool valid = false;                  ///< RS decode succeeded.
    int nErr = 0;                        ///< Corrected byte errors.
    std::array< int, 6 > errataPos = {}; ///< Error positions in the codeword.
    payload_t payload = {};              ///< Corrected payload.
};

}  // namespace Slate

#endif  // SLATE_DATATYPES_H
