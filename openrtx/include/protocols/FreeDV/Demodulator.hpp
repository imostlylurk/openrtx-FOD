/*
 * SPDX-FileCopyrightText: Copyright 2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef FDV_DEMODULATOR_H
#define FDV_DEMODULATOR_H

#include "protocols/FreeDV/Datatypes.hpp"
#include "protocols/FreeDV/Constants.hpp"
#include <cstdint>
#include <cstddef>
#include <array>

#ifndef __cplusplus
#error This header is C++ only!
#endif

namespace FreeDV
{

/**
 * FreeDV 2400B demodulator, a port of the reference fm-me-2fsk
 * receiver (codec2 fmfsk.c).
 *
 * The receive filter is a boxcar integrate-and-dump, one symbol wide,
 * evaluated at every sample offset. Manchester encoding guarantees a
 * spectral line at SYMBOL_RATE/2, from which fine symbol timing is
 * extracted; the filtered signal is then differentially decoded
 * (symbol-to-symbol sign change). A constant polarity inversion of
 * the input - arbitrary on an analog FM voice path - maps to every
 * output bit complemented; the deframer's dual-polarity unique word
 * search absorbs that at zero cost once locked.
 *
 * Because the two Manchester halves of each bit are decoded as
 * parallel candidate streams (sampled half a symbol apart), the
 * demodulator picks per call whichever stream shows the larger
 * transition energy - that choice, with the +-Ts/2 adjustment of the
 * next block length, also carries the clock offset tolerance.
 */
class Demodulator
{
public:

    Demodulator();
    ~Demodulator();

    /**
     * Initialise internal buffers.
     */
    void init();

    /**
     * Reset and deallocate internal buffers.
     */
    void terminate();

    /**
     * Number of samples the next demodulate() call expects. Varies by
     * +-SAMPLES_PER_SYMBOL/2 around FRAME_SAMPLES to track clock offset.
     */
    size_t getNin() const
    {
        return nin;
    }

    /**
     * Demodulate getNin() samples into 96 frame bits.
     *
     * @param baseband: getNin() input samples.
     * @param frame: output unpacked bits.
     */
    void demodulate(const float *baseband, frame_t& frame);

    /**
     * @return smoothed SNR estimate in dB (biased, reference formula).
     */
    float getSnrEst() const
    {
        return snrMean;
    }

    /**
     * @return estimated sample clock offset in ppm.
     */
    float getClockOffsetPpm() const
    {
        return ppm;
    }

    /**
     * @return last fine timing estimate, in samples.
     */
    float getRxTiming() const
    {
        return rxTiming;
    }

private:

    static constexpr size_t Ts   = SAMPLES_PER_SYMBOL;         // 10
    static constexpr size_t N    = FRAME_SAMPLES;              // 1920
    static constexpr size_t NSYM = FRAME_SYMBOLS;              // 192
    static constexpr size_t NMEM = N + Ts * 4;                 // 1960
    static constexpr size_t NFILT = (NSYM + 1) * Ts;           // 1930

    std::array< float, NMEM > oldSamps;   ///< Sample history.
    std::array< float, NFILT > rxFilt;    ///< Integrate-and-dump values.
    size_t nin;                           ///< Samples wanted next call.
    int lodd;                             ///< Last sampled value (odd stream).
    float normRxTiming;                   ///< Last normalised fine timing.
    float normRxTimingPrev;               ///< Previous one, for the ppm filter.
    float ppm;                            ///< Clock offset estimate.
    float snrMean;                        ///< Smoothed SNR estimate.
    float rxTiming;                       ///< Last timing, in samples.
};

}  // namespace FreeDV

#endif  // FDV_DEMODULATOR_H
