/*
 * SPDX-FileCopyrightText: Copyright 2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "protocols/Slate/Vocoder.hpp"

#include <cstdlib>
#include <cstring>

/*
 * codec2-vhf consumed directly; its public header pulls
 * codec2_internal.h, a C header with bare DSP constants (notably T)
 * and C11 _Static_assert, wrapped for C++ here.
 */
#ifdef __cplusplus
#define _Static_assert(cond, msg) static_assert(cond, msg)
extern "C"
{
#endif
#include "codec2_internal.h"
#include "codec2_vhf.h"
#ifdef __cplusplus
}
#endif
#undef T

namespace Slate
{

static constexpr size_t CODEC2_FRAME_SAMPLES = 320;  ///< 40 ms at 8 kHz

Vocoder::Vocoder() : encoder(nullptr), decoder(nullptr)
{
}

Vocoder::~Vocoder()
{
    terminate();
}

void Vocoder::init()
{
    if (encoder == nullptr)
    {
        encoder = malloc(sizeof(codec2_encoder_t));
        codec2_vhf_encoder_init(reinterpret_cast< codec2_encoder_t * >(encoder));
    }

    if (decoder == nullptr)
    {
        decoder = malloc(sizeof(codec2_decoder_t));
        codec2_vhf_decoder_init(reinterpret_cast< codec2_decoder_t * >(decoder));
    }
}

void Vocoder::terminate()
{
    free(encoder);
    free(decoder);
    encoder = nullptr;
    decoder = nullptr;
}

void Vocoder::encode(const int16_t *speech, payload_t& payload)
{
    auto *enc = reinterpret_cast< codec2_encoder_t * >(encoder);

    codec2_vhf_encode_1600(enc, payload.data(), speech);
    codec2_vhf_encode_1600(enc, payload.data() + 8,
                           speech + CODEC2_FRAME_SAMPLES);
}

void Vocoder::decode(const payload_t& payload, int16_t *speech)
{
    auto *dec = reinterpret_cast< codec2_decoder_t * >(decoder);

    codec2_vhf_decode_1600(dec, speech, payload.data());
    codec2_vhf_decode_1600(dec, speech + CODEC2_FRAME_SAMPLES,
                           payload.data() + 8);
}

}  // namespace Slate
