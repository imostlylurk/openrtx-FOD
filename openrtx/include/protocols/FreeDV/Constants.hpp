/*
 * SPDX-FileCopyrightText: Copyright 2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef FDV_CONSTANTS_H
#define FDV_CONSTANTS_H

#include "protocols/FreeDV/Datatypes.hpp"
#include <cstdint>
#include <array>
#include <cstddef>

#ifndef __cplusplus
#error This header is C++ only!
#endif

namespace FreeDV
{

/*
 * FreeDV 2400B: 2FSK+Manchester AFSK sized for an ordinary analog FM
 * voice channel (reference: codec2 fmfsk.c / freedv_vhf_framing.c,
 * "VHF frame A").
 *
 *   Rb 2400 bit/s -> Manchester doubles the symbol rate to Rs 4800
 *   symbol/s, 10 samples/symbol at 48 kHz. One 40 ms frame carries 96
 *   raw bits: 4 padding + 12 protocol + 24 voice + 16 UW + 28 voice +
 *   8 protocol (last two overlaid by varicode bits) + 4 padding.
 *   The codec2 1300 voice bits ride the frame unprotected, like the
 *   IMBE bits of P25 Phase 1: the UW is the only sync/FEC structure.
 */

static constexpr size_t SAMPLE_RATE        = 48000;
static constexpr size_t BIT_RATE           = 2400;
static constexpr size_t SYMBOL_RATE        = BIT_RATE * 2;  // Manchester
static constexpr size_t SAMPLES_PER_SYMBOL = SAMPLE_RATE / SYMBOL_RATE;

static constexpr size_t FRAME_BITS     = 96;
static constexpr size_t FRAME_SYMBOLS  = FRAME_BITS * 2;
static constexpr size_t FRAME_SAMPLES  = FRAME_SYMBOLS * SAMPLES_PER_SYMBOL;
static constexpr size_t FRAME_DURATION_MS = 40;

static constexpr size_t CODEC2_BITS  = 52;  ///< codec2 1300 bits per frame
static constexpr size_t CODEC2_BYTES = 7;
static constexpr size_t PROTO_BITS   = 20;
static constexpr size_t VC_BITS      = 2;
static constexpr size_t UW_BITS      = 16;

/* Bit offsets inside a 96 bit frame, per the reference frame layout. */
static constexpr size_t OFFSET_PAD_HEAD = 0;   ///< 4 padding bits
static constexpr size_t OFFSET_PROTO_1  = 4;   ///< 12 protocol bits
static constexpr size_t OFFSET_VOICE_1  = 16;  ///< 24 voice bits
static constexpr size_t OFFSET_UW       = 40;  ///< 16 UW bits
static constexpr size_t OFFSET_VOICE_2  = 56;  ///< 28 voice bits
static constexpr size_t OFFSET_PROTO_2  = 84;  ///< 8 protocol bits
static constexpr size_t OFFSET_VC       = 90;  ///< 2 varicode bits
static constexpr size_t OFFSET_PAD_TAIL = 92;  ///< 4 padding bits

/* Unique word bit error tolerances, per the reference deframer. */
static constexpr int UW_FIRST_TOL = 1;  ///< Tolerance on the first UW
static constexpr int UW_SYNC_TOL  = 3;  ///< Tolerance once synced
static constexpr int UW_MISS_TOL  = 4;  ///< Missed UWs before desync

/* Scaling of the +-1.0 modem symbols to int16 for the audio path. */
static constexpr float FMFSK_SCALE = 16383.0f;

/// Unique word marking a voice frame.
static const std::array< uint8_t, UW_BITS > UW_VOICE =
{
    0, 1, 1, 0, 0, 1, 1, 1,
    1, 0, 1, 0, 1, 1, 0, 1
};

/// Unique word marking a data frame.
static const std::array< uint8_t, UW_BITS > UW_DATA =
{
    1, 1, 1, 1, 0, 0, 0, 1,
    1, 1, 1, 1, 1, 1, 0, 0
};

/**
 * Blank voice frame prototype: padding and UW pre-placed, voice bits
 * zero, protocol bits from the reference (including its last two
 * nonzero padding-area bits).
 */
static const frame_t BLANK_FRAME =
{
    1, 0, 1, 0, 0, 1, 1, 1,   // Padding[0:3]  Proto[0:3]
    1, 0, 1, 0, 0, 1, 1, 1,   // Proto[4:11]
    0, 0, 0, 0, 0, 0, 0, 0,   // Voice[0:7]
    0, 0, 0, 0, 0, 0, 0, 0,   // Voice[8:15]
    0, 0, 0, 0, 0, 0, 0, 0,   // Voice[16:23]
    0, 1, 1, 0, 0, 1, 1, 1,   // UW[0:7]
    1, 0, 1, 0, 1, 1, 0, 1,   // UW[8:15]
    0, 0, 0, 0, 0, 0, 0, 0,   // Voice[24:31]
    0, 0, 0, 0, 0, 0, 0, 0,   // Voice[32:39]
    0, 0, 0, 0, 0, 0, 0, 0,   // Voice[40:47]
    0, 0, 0, 0, 0, 0, 1, 0,   // Voice[48:51] Proto[12:15]
    0, 1, 1, 1, 0, 0, 1, 0    // Proto[16:19] Padding[4:7]
};

}  // namespace FreeDV

#endif  // FDV_CONSTANTS_H
