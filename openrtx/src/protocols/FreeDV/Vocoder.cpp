/*
 * SPDX-FileCopyrightText: Copyright 2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "protocols/FreeDV/Vocoder.hpp"

#include <cstdlib>
#include <cstring>

/*
 * codec2-vhf is consumed directly, like the M17 codec path consumes
 * it: its public header pulls codec2_internal.h, a C header whose
 * bare DSP constants (notably T) collide with other headers and whose
 * C11 _Static_assert spelling does not exist in C++. It therefore
 * comes after every project include, wrapped for C++.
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

namespace FreeDV
{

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

void Vocoder::encode(const int16_t *speech, codecFrame_t& bits)
{
    codec2_vhf_encode_1300(reinterpret_cast< codec2_encoder_t * >(encoder),
                           bits.data(), speech);
}

void Vocoder::decode(const codecFrame_t& bits, int16_t *speech)
{
    codec2_vhf_decode_1300(reinterpret_cast< codec2_decoder_t * >(decoder),
                           speech, bits.data());
}

}  // namespace FreeDV
