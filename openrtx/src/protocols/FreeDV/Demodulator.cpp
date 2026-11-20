/*
 * SPDX-FileCopyrightText: Copyright 2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Faithful port of the fm-me-2fsk demodulator (codec2 fmfsk.c,
 * Brady O'Brien / David Rowe, LGPL-2.1). Numeric constants, operation
 * order and even the float-vs-int storage of the cross-call state
 * match the reference so golden interoperability holds.
 */

#include "protocols/FreeDV/Demodulator.hpp"

#include <cmath>
#include <cstring>

namespace FreeDV
{

Demodulator::Demodulator() : nin(N), lodd(0), normRxTiming(0.0f),
                             normRxTimingPrev(0.0f),
                             ppm(0.0f), snrMean(0.0f), rxTiming(0.0f)
{
}

Demodulator::~Demodulator()
{
}

void Demodulator::init()
{
    oldSamps.fill(0.0f);
    rxFilt.fill(0.0f);
    nin = N;
    lodd = 0;
    normRxTiming = 0.0f;
    normRxTimingPrev = 0.0f;
    ppm = 0.0f;
    snrMean = 0.0f;
    rxTiming = 0.0f;
}

void Demodulator::terminate()
{
}

void Demodulator::demodulate(const float *baseband, frame_t& frame)
{
    const size_t Fs = SAMPLE_RATE;
    const size_t Rs = SYMBOL_RATE;

    /* Shift in the new samples */
    const size_t nold = NMEM - nin;
    memmove(&oldSamps[0], &oldSamps[NMEM - nold], sizeof(float) * nold);
    memcpy(&oldSamps[nold], baseband, sizeof(float) * nin);

    /* Integrate-and-dump over one symbol at every sample offset */
    for (size_t i = 0; i < NFILT; i++)
    {
        float t = 0.0f;
        for (size_t j = i; j < i + Ts; j++)
            t += oldSamps[j];
        rxFilt[i] = t;
    }

    /*
     * Fine timing from the SYMBOL_RATE/2 line the Manchester encoding
     * provides: square the signal, correlate against a complex
     * oscillator at Rs/2, take the phase of the result.
     */
    float phiReal = 1.0f, phiImag = 0.0f;
    const float dphiReal = cosf(2.0f * (float)M_PI * (float)Rs / (float)Fs);
    const float dphiImag = sinf(2.0f * (float)M_PI * (float)Rs / (float)Fs);
    float xReal = 0.0f, xImag = 0.0f;

    for (size_t i = 0; i < NFILT; i++)
    {
        const float t = rxFilt[i] * rxFilt[i];

        /* x += t * phi */
        xReal += t * phiReal;
        xImag += t * phiImag;

        /* phi *= dphi */
        const float nr = dphiReal * phiReal - dphiImag * phiImag;
        const float ni = dphiReal * phiImag + dphiImag * phiReal;
        phiReal = nr;
        phiImag = ni;
    }

    normRxTiming = atan2f(xImag, xReal) / (2.0f * (float)M_PI) - 0.42f;
    rxTiming = (float)lroundf(normRxTiming * (float)Ts);

    /* Track the sample clock offset, ignoring timing jumps from the
     * nin changes themselves */
    const float dNorm = normRxTiming - normRxTimingPrev;
    normRxTimingPrev = normRxTiming;
    if (fabsf(dNorm) < 0.2f)
    {
        const float appm = 1e6f * dNorm / (float)NSYM;
        ppm = 0.9f * ppm + 0.1f * appm;
    }

    /* Where the symbol centres sit in rxFilt */
    const int sampleOffset = (int)(Ts / 2) + (int)Ts
        + (int)lroundf(normRxTiming * (float)Ts) - 1;

    /* Ask for more or fewer samples next time to absorb the clock
     * offset (reference thresholds) */
    size_t nextNin = N;
    if (normRxTiming > -0.2f)
        nextNin += Ts / 2;
    if (normRxTiming < -0.65f)
        nextNin -= Ts / 2;
    nin = nextNin;

    /* Differential decode of the two half-symbol streams */
    float lastv = (float)lodd;
    float lastFabsV = fabsf(lastv);
    float apEven = 0.0f, apOdd = 0.0f;
    float varSignal = 0.0f, varNoise = 0.0f;

    for (size_t i = 0; i < NSYM; i++)
    {
        float currv = rxFilt[sampleOffset + (i * Ts)];
        float mdiff = lastv - currv;
        const uint8_t mbit = (mdiff > 0) ? 1 : 0;
        lastv = currv;

        varSignal += currv * currv;

        /* Noise power estimate: variance of the differentiated signal,
         * halved, computed on the absolute values */
        currv = fabsf(currv);
        varNoise += (currv - lastFabsV) * (currv - lastFabsV);
        lastFabsV = currv;

        mdiff = (mdiff > 0) ? mdiff : -mdiff;

        if ((i % 2) == 1)
        {
            apEven += mdiff;
            frame[i >> 1] |= mbit ? 0x1 : 0x0;
        }
        else
        {
            apOdd += mdiff;
            frame[i >> 1] = mbit ? 0x2 : 0x0;
        }
    }

    varNoise *= 0.5f;

    /* Keep the more energetic candidate stream */
    if (apEven > apOdd)
    {
        for (size_t i = 0; i < frame.size(); i++)
            frame[i] &= 0x1;
    }
    else
    {
        for (size_t i = 0; i < frame.size(); i++)
            frame[i] = (frame[i] & 0x2) >> 1;
    }

    /* Reference stores the last signed sample as an int */
    lodd = (int)lastv;

    /* SNR estimate, smoothed; biased to -5 dB for zero input */
    varSignal += 1e-6f / 3.1f;
    varNoise += 1e-6f;
    const float snr = 10.0f * log10f(varSignal / varNoise);
    if (snrMean < 0.1f)
        snrMean = snr;
    else
        snrMean = 0.9f * snrMean + 0.1f * snr;
}

}  // namespace FreeDV
