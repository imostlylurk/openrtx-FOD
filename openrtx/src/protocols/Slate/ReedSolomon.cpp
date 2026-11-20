/*
 * SPDX-FileCopyrightText: Copyright 2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Faithful port of the SLATE reference RS(22,16) codec
 * (SLATE-Protocol/c/rs.c, LGPL-compatible reference by the protocol
 * author). Table setup, LFSR encoding and the
 * Berlekamp-Massey/Chien/Forney decoder match the reference exactly.
 */

#include "protocols/Slate/ReedSolomon.hpp"
#include "protocols/Slate/Constants.hpp"

#include <cstring>

namespace Slate
{

static constexpr int NSYM = FEC_B;   // 6
static constexpr int N    = DATA_B;  // 22
static constexpr int K    = PAYLOAD_B;  // 16

static uint8_t gfExp[512];
static uint8_t gfLog[256];
static uint8_t genPoly[NSYM + 1];
static bool initialised = false;

static void gfInit()
{
    int x = 1;
    for (int i = 0; i < 255; i++)
    {
        gfExp[i] = (uint8_t)x;
        gfLog[x] = (uint8_t)i;
        x <<= 1;
        if (x & 0x100)
            x ^= 0x11D;
    }
    for (int i = 255; i < 512; i++)
        gfExp[i] = gfExp[i - 255];
    gfLog[0] = 0;
}

uint8_t ReedSolomon::gfMul(uint8_t a, uint8_t b)
{
    if (a == 0 || b == 0)
        return 0;
    return gfExp[gfLog[a] + gfLog[b]];
}

uint8_t ReedSolomon::gfDiv(uint8_t a, uint8_t b)
{
    if (a == 0)
        return 0;
    if (b == 0)
        return 0;  // undefined; guard as the reference does
    return gfExp[(gfLog[a] + 255 - gfLog[b]) % 255];
}

void ReedSolomon::init()
{
    if (initialised)
        return;

    gfInit();

    /* g(x) = prod_{i=0}^{nsym-1} (x + alpha^i), genPoly[i] = coeff of x^i */
    memset(genPoly, 0, sizeof(genPoly));
    genPoly[0] = 1;
    for (int i = 0; i < NSYM; i++)
    {
        uint8_t root = gfExp[i];
        for (int j = NSYM; j >= 1; j--)
            genPoly[j] = genPoly[j - 1] ^ gfMul(root, genPoly[j]);
        genPoly[0] = gfMul(root, genPoly[0]);
    }

    initialised = true;
}

void ReedSolomon::encode(const payload_t& payload, codeword_t& cw)
{
    init();

    uint8_t par[NSYM];
    memset(par, 0, sizeof(par));

    for (int i = 0; i < K; i++)
    {
        uint8_t fb = payload[i] ^ par[0];
        if (fb)
        {
            for (int j = 0; j < NSYM - 1; j++)
                par[j] = par[j + 1] ^ gfMul(genPoly[NSYM - 1 - j], fb);
            par[NSYM - 1] = gfMul(genPoly[0], fb);
        }
        else
        {
            memmove(par, par + 1, NSYM - 1);
            par[NSYM - 1] = 0;
        }
    }

    memcpy(cw.data(), payload.data(), K);
    memcpy(cw.data() + K, par, NSYM);
}

int ReedSolomon::decode(codeword_t& recv, std::array< int, 6 >& errataPos)
{
    init();

    /* Syndromes S_j = r(alpha^j), recv[0] the highest-degree coefficient */
    uint8_t syn[NSYM];
    for (int j = 0; j < NSYM; j++)
    {
        uint8_t val = 0;
        for (int i = 0; i < N; i++)
            val = recv[i] ^ gfMul(gfExp[j], val);
        syn[j] = val;
    }

    bool zero = true;
    for (int j = 0; j < NSYM; j++)
        if (syn[j])
            zero = false;

    if (zero)
        return 0;

    /* Berlekamp-Massey */
    uint8_t sigma[NSYM + 1], oldSigma[NSYM + 1];
    memset(sigma, 0, sizeof(sigma));
    sigma[0] = 1;
    memset(oldSigma, 0, sizeof(oldSigma));
    oldSigma[0] = 1;
    int L = 0, m = 1;
    uint8_t b = 1;

    for (int n = 0; n < NSYM; n++)
    {
        uint8_t d = syn[n];
        for (int i = 1; i <= L; i++)
            d ^= gfMul(sigma[i], syn[n - i]);

        if (d == 0)
        {
            m++;
        }
        else if (2 * L <= n)
        {
            uint8_t tmp[NSYM + 1];
            memcpy(tmp, sigma, sizeof(tmp));
            uint8_t c = gfDiv(d, b);
            for (int i = 0; i + m <= NSYM; i++)
                sigma[i + m] ^= gfMul(c, oldSigma[i]);
            L = n + 1 - L;
            memcpy(oldSigma, tmp, sizeof(oldSigma));
            b = d;
            m = 1;
        }
        else
        {
            uint8_t c = gfDiv(d, b);
            for (int i = 0; i + m <= NSYM; i++)
                sigma[i + m] ^= gfMul(c, oldSigma[i]);
            m++;
        }
    }

    int sigmaDeg = L;
    if (sigmaDeg == 0)
        return -1;

    /* Chien search: for position pos, X^-1 = alpha^{234+pos} (n=22) */
    int nErr = 0;
    for (int pos = 0; pos < N; pos++)
    {
        uint8_t xi = gfExp[(234 + pos) % 255];
        uint8_t val = 0;
        uint8_t pow = 1;
        for (int j = 0; j <= sigmaDeg; j++)
        {
            val ^= gfMul(sigma[j], pow);
            pow = gfMul(pow, xi);
        }
        if (val == 0)
        {
            if (nErr >= NSYM)
                return -1;
            errataPos[nErr++] = pos;
        }
    }

    if (nErr != sigmaDeg)
        return -1;

    /* Forney: Omega(x) = S(x)*sigma(x) mod x^nsym */
    uint8_t omega[NSYM];
    memset(omega, 0, sizeof(omega));
    for (int k = 0; k < NSYM; k++)
        for (int i = 0; i <= k; i++)
        {
            int j = k - i;
            if (j <= sigmaDeg)
                omega[k] ^= gfMul(syn[i], sigma[j]);
        }

    for (int e = 0; e < nErr; e++)
    {
        int pos = errataPos[e];
        uint8_t X = gfExp[(21 - pos + 255) % 255];
        uint8_t Xi = gfExp[(234 + pos) % 255];

        uint8_t ov = 0, pow = 1;
        for (int k = 0; k < NSYM; k++)
        {
            ov ^= gfMul(omega[k], pow);
            pow = gfMul(pow, Xi);
        }

        /* sigma'(Xi): odd-index coefficients only */
        uint8_t sp = 0;
        pow = 1;
        for (int j = 1; j <= sigmaDeg; j++)
        {
            if (j & 1)
                sp ^= gfMul(sigma[j], pow);
            pow = gfMul(pow, Xi);
        }

        if (sp == 0)
            return -1;

        uint8_t errVal = gfMul(X, gfDiv(ov, sp));
        recv[pos] ^= errVal;
    }

    return nErr;
}

}  // namespace Slate
