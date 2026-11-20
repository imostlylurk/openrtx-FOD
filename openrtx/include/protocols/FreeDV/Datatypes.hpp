/*
 * SPDX-FileCopyrightText: Copyright 2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef FDV_DATATYPES_H
#define FDV_DATATYPES_H

#include <cstdint>
#include <array>

#ifndef __cplusplus
#error This header is C++ only!
#endif

namespace FreeDV
{

/**
 * One 96 bit FreeDV 2400B frame, one unpacked bit (0/1) per element.
 */
using frame_t = std::array< uint8_t, 96 >;

/**
 * One 40 ms codec2 1300 frame: 52 bits packed MSB-first into 7 bytes.
 */
using codecFrame_t = std::array< uint8_t, 7 >;

/**
 * Protocol side channel bits, 20 bits packed MSB-first into 3 bytes.
 */
using proto_t = std::array< uint8_t, 3 >;

/**
 * Varicode side channel bits carried by one frame.
 */
using vc_t = std::array< uint8_t, 2 >;

/**
 * Baseband samples of one frame at 48 kHz (discriminator input of an
 * analog FM channel on receive).
 */
using baseband_t = std::array< float, 1920 >;

enum class FrameType : uint8_t
{
    UNKNOWN = 0,    ///< Frame type not yet determined.
    VOICE   = 1,    ///< Voice frame (voice unique word).
    DATA    = 2     ///< Data frame (data unique word).
};

/**
 * Payload of a data frame: 64 bits of data plus the framing side bits.
 */
struct DataFrame
{
    std::array< uint8_t, 8 > data; ///< Data bits, packed MSB-first.
    bool fromBit;                  ///< "From" flag bit.
    bool bcastBit;                 ///< Broadcast flag bit.
    uint8_t endBits;               ///< 4 protocol end bits, MSB-first.
};

}  // namespace FreeDV

#endif  // FDV_DATATYPES_H
