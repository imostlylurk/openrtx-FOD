/*
 * SPDX-FileCopyrightText: Copyright 2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef SLATE_REEDSOLOMON_H
#define SLATE_REEDSOLOMON_H

#include "protocols/Slate/Datatypes.hpp"
#include <cstdint>

#ifndef __cplusplus
#error This header is C++ only!
#endif

namespace Slate
{

/**
 * RS(22,16) over GF(2^8), shortened from RS(255,249):
 * prim 0x11D, generator alpha = 2, fcr = 0 (compatible with the
 * reference SLATE implementation and Python reedsolo). Corrects up
 * to 3 byte errors per codeword.
 */
class ReedSolomon
{
public:

    /**
     * Build the GF tables and the generator polynomial. Idempotent.
     */
    static void init();

    /**
     * Systematic encode: 16-byte payload -> 22-byte codeword
     * [payload | parity].
     */
    static void encode(const payload_t& payload, codeword_t& cw);

    /**
     * Decode a received 22-byte word.
     *
     * @param recv: received word, modified in place with corrections.
     * @param errataPos: byte indices of corrected errors, filled in.
     * @return number of corrected errors (0..3), or -1 if
     *      uncorrectable.
     */
    static int decode(codeword_t& recv, std::array< int, 6 >& errataPos);

private:

    static uint8_t gfMul(uint8_t a, uint8_t b);
    static uint8_t gfDiv(uint8_t a, uint8_t b);
};

}  // namespace Slate

#endif  // SLATE_REEDSOLOMON_H
