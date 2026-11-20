/*
 * SPDX-FileCopyrightText: Copyright 2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef FDV_FRAMEDECODER_H
#define FDV_FRAMEDECODER_H

#include "protocols/FreeDV/Datatypes.hpp"
#include "protocols/FreeDV/Constants.hpp"
#include <cstdint>

#ifndef __cplusplus
#error This header is C++ only!
#endif

namespace FreeDV
{

/**
 * Outcome of feeding one demodulated frame's bits to the decoder.
 */
struct DecodeResult
{
    bool extracted;     ///< A frame was extracted at its UW position.
    FrameType type;     ///< Payload type of the last matched UW.
};

/**
 * FreeDV 2400B deframer and sync state machine.
 *
 * Bits are pushed one frame at a time into a circular 96 bit buffer.
 * Out of sync, every bit position is tested against the voice and
 * data unique words on both polarities: an inverted analog channel
 * makes the differential demodulator emit complemented bits, so the
 * deframer locks on the inverted stream instead; once synced, the UW
 * is re-checked every 96 bits and the frame is extracted regardless,
 * so a lost UW costs payload only after UW_MISS_TOL consecutive
 * misses.
 */
class FrameDecoder
{
public:

    FrameDecoder();

    /**
     * Reset the sync state machine and buffers.
     */
    void reset();

    /**
     * Feed 96 demodulated bits.
     *
     * @param bits: unpacked frame bits out of the demodulator.
     * @return extraction outcome for this block.
     */
    DecodeResult feed(const frame_t& bits);

    /**
     * @return true while the deframer is synchronized.
     */
    bool synchronized() const
    {
        return state == ST_SYNC;
    }

    /**
     * @return smoothed UW bit error rate estimate.
     */
    float getBerEst() const
    {
        return berEst;
    }

    /**
     * Latest voice payload extracted.
     */
    const codecFrame_t& getCodec2() const
    {
        return codec2;
    }

    /**
     * Latest protocol bits extracted (20 bits, packed MSB-first).
     */
    const proto_t& getProto() const
    {
        return proto;
    }

    /**
     * Latest varicode side channel bits extracted.
     */
    const vc_t& getVc() const
    {
        return vc;
    }

    /**
     * Latest data frame payload extracted.
     */
    const DataFrame& getDataFrame() const
    {
        return dataFrame;
    }

private:

    static constexpr int ST_NOSYNC = 0;
    static constexpr int ST_SYNC   = 1;

    /* Match the voice and data UWs at their expected circular buffer
     * position, with tolerance; returns the payload type of the best
     * match and its error count. */
    bool matchUw(const uint8_t *bits, int tol, int& diff, FrameType& type);

    void extractVoice(const uint8_t *bits);
    void extractData(const uint8_t *bits);

    std::array< uint8_t, FRAME_BITS > strBits;  ///< Circular bit buffer.
    std::array< uint8_t, FRAME_BITS > invBits;  ///< Its inversion.
    int state;
    size_t bitPtr;
    int lastUw;
    int missCnt;
    bool onInvBits;
    float berEst;
    unsigned long totalUwBits;
    unsigned long totalUwErr;

    codecFrame_t codec2;
    proto_t proto;
    vc_t vc;
    DataFrame dataFrame;
};

}  // namespace FreeDV

#endif  // FDV_FRAMEDECODER_H
