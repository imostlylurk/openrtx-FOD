/*
 * SPDX-FileCopyrightText: Copyright 2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef FDV_VARICODE_H
#define FDV_VARICODE_H

#include <cstdint>
#include <cstddef>

#ifndef __cplusplus
#error This header is C++ only!
#endif

namespace FreeDV
{

/**
 * PSK31-style varicode codec used by the FreeDV 2400B two bit per
 * frame text side channel. Codes are MSB-first with at least two
 * zero bits between characters.
 */
class Varicode
{
public:

    static constexpr size_t MAX_BITS = 10 + 2;

    /**
     * Encode one ASCII character into unpacked bits.
     *
     * @param c: character to encode (>= 128 replaced by space).
     * @param bits: output buffer, at least MAX_BITS elements.
     * @return number of bits written.
     */
    static size_t encode(char c, uint8_t *bits);

    /**
     * Decode a stream of bits, one call per received bit.
     *
     * @param bit: the received bit.
     * @param out: decoded character, if any.
     * @return true when a character was decoded.
     */
    bool decode(uint8_t bit, char& out);

    /**
     * Reset the decoder state.
     */
    void reset();

private:

    int state = 0;
    int nZeros = 0;
    int vLen = 0;
    uint16_t packed = 0;
};

}  // namespace FreeDV

#endif  // FDV_VARICODE_H
