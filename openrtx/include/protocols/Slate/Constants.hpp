/*
 * SPDX-FileCopyrightText: Copyright 2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef SLATE_CONSTANTS_H
#define SLATE_CONSTANTS_H

#include "protocols/Slate/Datatypes.hpp"
#include <cstdint>
#include <cstddef>

#ifndef __cplusplus
#error This header is C++ only!
#endif

namespace Slate
{

/*
 * SLATE v1.0: AFSK over an analog FM voice path.
 *
 *   2400 bit/s Manchester encoded onto a 4800 baud two-tone signal,
 *   mark 900 Hz / space 2400 Hz, 20 samples per bit at 48 kHz. One
 *   192 bit frame (80 ms) = 16-bit unique word + RS(22,16) codeword.
 *   The unique word doubles as the frame type and polarity indicator;
 *   sync is FEC-validated - a UW candidate counts only when the
 *   codeword behind it decodes. A mark-tone wake segment (150 ms
 *   head, 20 ms between concatenated frames) opens squelch and
 *   settles AGC but carries no synchronization information.
 */

static constexpr size_t SAMPLE_RATE     = 48000;
static constexpr size_t BIT_RATE        = 2400;
static constexpr size_t SYMBOL_RATE     = 4800;   // Manchester halves it
static constexpr size_t SAMPLES_PER_BIT = SAMPLE_RATE / BIT_RATE;      // 20
static constexpr size_t SAMPLES_PER_HALF = SAMPLES_PER_BIT / 2;       // 10

static constexpr float F_MARK  = 900.0f;   ///< Tone of a "mark" symbol
static constexpr float F_SPACE = 2400.0f;  ///< Tone of a "space" symbol
static constexpr float FREQ_THRESHOLD = (F_MARK + F_SPACE) / 2.0f;

static constexpr size_t UW_BITS    = 16;
static constexpr size_t PAYLOAD_B  = 16;
static constexpr size_t FEC_B      = 6;
static constexpr size_t DATA_B     = PAYLOAD_B + FEC_B;   // 22
static constexpr size_t FRAME_B    = 2 + DATA_B;          // 24
static constexpr size_t FRAME_BITS = FRAME_B * 8;         // 192

static constexpr size_t PREAMBLE_MS = 150;  ///< Wake tone ahead of first frame
static constexpr size_t GAP_MS      = 20;   ///< Mark tone between frames

static constexpr float TX_AMPLITUDE = 0.75f;  ///< Of full scale

/// Unique words, per spec 4.1 (normal and inverted variants). Each
/// inverted word is the exact complement of its normal partner, and
/// every cross-pair distance is 8 bits (corrected 2026-11-20: the
/// draft listed 0x085C for the inverted text word, which sits only 7
/// bits from the voice word - the complement 0x815C restores the
/// fully symmetric set).
enum UniqueWord : uint16_t
{
    UW_VOICE_N = 0x8EAC,
    UW_VOICE_I = 0x7153,
    UW_TEXT_N  = 0x7EA3,
    UW_TEXT_I  = 0x815C
};

}  // namespace Slate

#endif  // SLATE_CONSTANTS_H
