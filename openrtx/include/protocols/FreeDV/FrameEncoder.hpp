/*
 * SPDX-FileCopyrightText: Copyright 2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef FDV_FRAMEENCODER_H
#define FDV_FRAMEENCODER_H

#include "protocols/FreeDV/Datatypes.hpp"
#include "protocols/FreeDV/Constants.hpp"
#include <cstdint>

#ifndef __cplusplus
#error This header is C++ only!
#endif

namespace FreeDV
{

/**
 * FreeDV 2400B frame builder: places codec2, protocol and varicode
 * bits into the 96 bit "VHF frame A" layout around the unique word.
 */
class FrameEncoder
{
public:

    /**
     * Build a voice frame.
     *
     * @param codec2: 52 codec2 bits packed MSB-first in 7 bytes.
     * @param proto: 20 protocol bits packed MSB-first in 3 bytes, or
     *      nullptr to keep the blank frame's defaults.
     * @param vc: 2 varicode side channel bits, or nullptr to leave the
     *      last two protocol bits in place.
     * @param frame: output unpacked frame bits.
     */
    static void buildVoiceFrame(const codecFrame_t& codec2,
                                const proto_t *proto,
                                const vc_t *vc,
                                frame_t& frame);

    /**
     * Build a data frame around the data unique word.
     *
     * @param data: payload, 64 bits packed MSB-first in 8 bytes.
     * @param frame: output unpacked frame bits.
     */
    static void buildDataFrame(const DataFrame& data, frame_t& frame);
};

}  // namespace FreeDV

#endif  // FDV_FRAMEENCODER_H
