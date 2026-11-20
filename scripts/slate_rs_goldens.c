/*
 * Generate RS(22,16) golden vectors for the OpenRTX SLATE mode tests
 * from the reference implementation (SLATE-Protocol/c/rs.c).
 *
 * Build:
 *   gcc -O2 -I <SLATE-Protocol>/c -o slate_rs_goldens \
 *       scripts/slate_rs_goldens.c <SLATE-Protocol>/c/rs.c
 *
 * Output: C header on stdout; redirect into tests/unit/Slate_goldens.inc.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "rs.h"

static void dump(const char *name, const uint8_t *v, int n)
{
    printf("static const uint8_t %s[%d] = {", name, n);
    for (int i = 0; i < n; i++)
        printf("%s0x%02X", i ? "," : "", v[i]);
    printf("};\n");
}

static uint16_t lfsr = 0xACE1;
static uint8_t lfsr_bit(void)
{
    uint8_t b = (lfsr ^ (lfsr >> 2) ^ (lfsr >> 3) ^ (lfsr >> 5)) & 1;
    lfsr = (lfsr >> 1) | (b << 15);
    return b;
}
static uint8_t lfsr_byte(void)
{
    uint8_t v = 0;
    for (int i = 0; i < 8; i++)
        v = (v << 1) | lfsr_bit();
    return v;
}

int main(void)
{
    rs_init();

    uint8_t msg[RS_K], cw[RS_N];
    for (int i = 0; i < RS_K; i++)
        msg[i] = lfsr_byte();
    dump("goldRsMsg", msg, RS_K);

    rs_encode(msg, cw);
    dump("goldRsCw", cw, RS_N);

    /* Three byte errors inside the codeword: decode must correct all
     * of them, with positions and payload intact */
    uint8_t recv[RS_N];
    memcpy(recv, cw, RS_N);
    recv[1] ^= 0xFF;
    recv[9] ^= 0x55;
    recv[19] ^= 0x0F;
    dump("goldRsRecv3", recv, RS_N);

    uint8_t corrected[RS_K];
    int errata[RS_NSYM];
    int n = rs_decode(recv, corrected, errata);
    printf("static const int goldRs3Errs = %d;\n", n);
    printf("static const int goldRs3Pos[%d] = {", n > 0 ? n : 1);
    for (int i = 0; i < (n > 0 ? n : 1); i++)
        printf("%s%d", i ? "," : "", i < n ? errata[i] : -1);
    printf("};\n");
    dump("goldRs3Fixed", corrected, RS_K);

    /* Four byte errors: beyond the t=3 correction radius */
    memcpy(recv, cw, RS_N);
    recv[0] ^= 0x11;
    recv[5] ^= 0x22;
    recv[10] ^= 0x33;
    recv[21] ^= 0x44;
    n = rs_decode(recv, corrected, errata);
    printf("static const int goldRs4Errs = %d;\n", n);

    /* All-zero payload is a legal codeword */
    memset(msg, 0, RS_K);
    rs_encode(msg, cw);
    dump("goldRsZeroCw", cw, RS_N);

    return 0;
}
