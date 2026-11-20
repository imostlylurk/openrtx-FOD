/*
 * SPDX-FileCopyrightText: Copyright 2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef SLATE_FRAMEDECODER_H
#define SLATE_FRAMEDECODER_H

#include "protocols/Slate/Datatypes.hpp"
#include "protocols/Slate/Constants.hpp"
#include <cstdint>
#include <cstddef>

#ifndef __cplusplus
#error This header is C++ only!
#endif

namespace Slate
{

/**
 * SLATE bit-level deframer with FEC-validated sync (spec 2.3/5):
 * a unique word candidate counts only when the 22-byte codeword
 * behind it RS-decodes. An exact UW with a dead codeword is a
 * destroyed frame and skipped wholesale; a fuzzy (<= 2 bit error)
 * UW with a dead codeword is treated as noise and the search
 * resumes one bit later, so false hits cost a retry, not a frame.
 */
class FrameDecoder
{
public:

    /**
     * Find the next valid frame in a bit stream.
     *
     * @param bits: unpacked bits (0/1).
     * @param nBits: number of bits available.
     * @param start: bit index to start searching from.
     * @param endOut: bit index just past the accepted codeword.
     * @param frame: decoded frame (type, polarity, corrections,
     *      payload).
     * @return true when a FEC-valid frame was accepted.
     */
    static bool findFrame(const uint8_t *bits, size_t nBits, size_t start,
                          size_t& endOut, DecodedFrame& frame);

private:

    struct UwHit
    {
        FrameType type;
        bool inverted;
        bool fuzzy;
    };

    /* Scan for a UW at or after start: pass 1 exact, pass 2 fuzzy
     * (<= 2 bit errors). Returns the bit offset of the hit. */
    static int scanForUw(const uint8_t *bits, size_t nBits, size_t start,
                         UwHit& hit);
};

}  // namespace Slate

#endif  // SLATE_FRAMEDECODER_H
