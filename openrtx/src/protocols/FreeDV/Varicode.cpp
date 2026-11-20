/*
 * SPDX-FileCopyrightText: Copyright 2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Port of the PSK31 varicode codec (codec2 varicode.c and
 * varicode_table.h, David Rowe / Clint Turner KA7OEI / Peter Martinez
 * G3PLX, LGPL-2.1). FreeDV 2400B uses code table 1 only.
 */

#include "protocols/FreeDV/Varicode.hpp"

namespace FreeDV
{

/* Two bytes per ASCII character 0-127: the varicode bits, MSB-first,
 * terminated by the inter-character run of at least two zeroes (the
 * trailing zero run is part of the table entries). */
static const uint8_t varicodeTable1[256] =
{
    0b10101010, 0b11000000, 0b10110110, 0b11000000, 0b10111011, 0b01000000, 0b11011101, 0b11000000,
    0b10111010, 0b11000000, 0b11010111, 0b11000000, 0b10111011, 0b11000000, 0b10111111, 0b01000000,
    0b10111111, 0b11000000, 0b11101111, 0b00000000, 0b11101000, 0b00000000, 0b11011011, 0b11000000,
    0b10110111, 0b01000000, 0b11111000, 0b00000000, 0b11011101, 0b01000000, 0b11101010, 0b11000000,
    0b10111101, 0b11000000, 0b10111101, 0b01000000, 0b11101011, 0b01000000, 0b11101011, 0b11000000,
    0b11010110, 0b11000000, 0b11011010, 0b11000000, 0b11011011, 0b01000000, 0b11010101, 0b11000000,
    0b11011110, 0b11000000, 0b11011111, 0b01000000, 0b11101101, 0b11000000, 0b11010101, 0b01000000,
    0b11010111, 0b01000000, 0b11101110, 0b11000000, 0b10111110, 0b11000000, 0b11011111, 0b11000000,
    0b10000000, 0b00000000, 0b11111111, 0b10000000, 0b10101111, 0b10000000, 0b11111010, 0b10000000,
    0b11101101, 0b10000000, 0b10110101, 0b01000000, 0b10101110, 0b11000000, 0b10111111, 0b10000000,
    0b11111011, 0b00000000, 0b11110111, 0b00000000, 0b10110111, 0b10000000, 0b11101111, 0b10000000,
    0b11101010, 0b00000000, 0b11010100, 0b00000000, 0b10101110, 0b00000000, 0b11010111, 0b10000000,
    0b10110111, 0b00000000, 0b10111101, 0b00000000, 0b11101101, 0b00000000, 0b11111111, 0b00000000,
    0b10111011, 0b10000000, 0b10101101, 0b10000000, 0b10110101, 0b10000000, 0b11010110, 0b10000000,
    0b11010101, 0b10000000, 0b11011011, 0b10000000, 0b11110101, 0b00000000, 0b11011110, 0b10000000,
    0b11110110, 0b10000000, 0b10101010, 0b00000000, 0b11101011, 0b10000000, 0b10101011, 0b11000000,
    0b10101111, 0b01000000, 0b11111010, 0b00000000, 0b11101011, 0b00000000, 0b10101101, 0b00000000,
    0b10110101, 0b00000000, 0b11101110, 0b00000000, 0b11011011, 0b00000000, 0b11111101, 0b00000000,
    0b10101010, 0b10000000, 0b11111110, 0b00000000, 0b11111110, 0b10000000, 0b10111110, 0b10000000,
    0b11010111, 0b00000000, 0b10111011, 0b00000000, 0b11011101, 0b00000000, 0b10101011, 0b00000000,
    0b11010101, 0b00000000, 0b11101110, 0b10000000, 0b10101111, 0b00000000, 0b11011110, 0b00000000,
    0b11011010, 0b00000000, 0b10101011, 0b10000000, 0b11011010, 0b10000000, 0b10101110, 0b10000000,
    0b10111010, 0b10000000, 0b10111101, 0b10000000, 0b10101011, 0b01000000, 0b11111011, 0b10000000,
    0b11110111, 0b10000000, 0b11111101, 0b10000000, 0b10101111, 0b11000000, 0b10110110, 0b10000000,
    0b10110111, 0b11000000, 0b10110000, 0b00000000, 0b10111110, 0b00000000, 0b10111100, 0b00000000,
    0b10110100, 0b00000000, 0b11000000, 0b00000000, 0b11110100, 0b00000000, 0b10110110, 0b00000000,
    0b10101100, 0b00000000, 0b11010000, 0b00000000, 0b11110101, 0b10000000, 0b10111111, 0b00000000,
    0b11011000, 0b00000000, 0b11101100, 0b00000000, 0b11110000, 0b00000000, 0b11100000, 0b00000000,
    0b11111100, 0b00000000, 0b11011111, 0b10000000, 0b10101000, 0b00000000, 0b10111000, 0b00000000,
    0b10100000, 0b00000000, 0b11011100, 0b00000000, 0b11110110, 0b00000000, 0b11010110, 0b00000000,
    0b11011111, 0b00000000, 0b10111010, 0b00000000, 0b11101010, 0b10000000, 0b10101101, 0b11000000,
    0b11011101, 0b10000000, 0b10101101, 0b01000000, 0b10110101, 0b11000000, 0b11101101, 0b01000000
};

size_t Varicode::encode(char c, uint8_t *bits)
{
    if ((unsigned char)c >= 128)
        c = ' ';

    const unsigned index = 2 * (unsigned char)c;
    uint16_t packed = ((uint16_t)varicodeTable1[index] << 8)
                    + varicodeTable1[index + 1];

    int nZeros = 0;
    size_t nOut = 0;
    while ((nZeros < 2) && (nOut < MAX_BITS))
    {
        if (packed & 0x8000)
        {
            bits[nOut] = 1;
            nZeros = 0;
        }
        else
        {
            bits[nOut] = 0;
            nZeros++;
        }
        packed <<= 1;
        nOut++;
    }

    return nOut;
}

void Varicode::reset()
{
    state = 0;
    nZeros = 0;
    vLen = 0;
    packed = 0;
}

bool Varicode::decode(uint8_t bit, char& out)
{
    if (state == 0)
    {
        /* Idle: wait for the first one bit of a character */
        if (bit == 0)
            return false;
        state = 1;
    }

    bool found = false;

    if (bit != 0)
    {
        packed |= (uint16_t)(0x8000 >> vLen);
        nZeros = 0;
    }
    else
    {
        nZeros++;
    }
    vLen++;

    if (nZeros == 2)
    {
        /* End of character: look the code up; with bit errors there
         * may be no match at all */
        const uint8_t byte1 = (uint8_t)(packed >> 8);
        const uint8_t byte2 = (uint8_t)(packed & 0xFF);

        for (int i = 0; i < 128; i++)
        {
            if ((byte1 == varicodeTable1[2 * i])
                && (byte2 == varicodeTable1[2 * i + 1]))
            {
                found = true;
                out = (char)i;
            }
        }

        reset();
    }
    else if (vLen > (int)MAX_BITS)
    {
        /* Code ran too long: bit error, resynchronise */
        reset();
    }

    return found;
}

}  // namespace FreeDV
