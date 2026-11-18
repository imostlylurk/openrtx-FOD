/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "protocols/P25/modem/Vocoder.hpp"
#include "hwconfig.h"

#ifdef CONFIG_P25

#include <assert.h>

namespace P25
{

void VocoderEncoder::init()
{
    assert(imbe2_encoder_state_size() <= ENC_STATE_SIZE);
    imbe2_encoder_init(encState);
#ifdef P25_IMBE_ENHANCED
    // Enhanced analysis (line 16): leash-continuity pitch tracking, wider
    // voicing hysteresis, stricter octave-switch gating, min-statistics
    // noise gate. Frames stay standard 88-bit IMBE: any P25 receiver can
    // decode them; only the TX analysis changes.
    imbe2_encoder_set_enh(encState, 1);
#endif
    initialised = true;
}

void VocoderEncoder::terminate()
{
    initialised = false;
}

void VocoderEncoder::encode(const int16_t *speech, uint8_t *bits)
{
    assert(initialised);
    imbe2_encode(encState, bits, speech);
}

void VocoderDecoder::init()
{
    assert(imbe2_decoder_state_size() <= DEC_STATE_SIZE);
    imbe2_decoder_init(decState);
    initialised = true;
}

void VocoderDecoder::terminate()
{
    initialised = false;
}

void VocoderDecoder::decode(const uint8_t *bits, int16_t *speech)
{
    assert(initialised);
    imbe2_decode(decState, speech, bits);
}

} /* P25 */

#endif /* CONFIG_P25 */
