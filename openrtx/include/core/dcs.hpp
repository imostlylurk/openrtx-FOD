/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef CORE_DCS_HPP
#define CORE_DCS_HPP

#include <cstddef>
#include <cstdint>

/**
 * Digital Coded Squelch (DCS), 1500 Hz family.
 *
 * Two framings share the analog front end:
 *
 *  - DQT/DPL (Motorola land-mobile family, what the C-series and the
 *    MD-3x0 generation transmit): amplitude-keyed 1500 Hz, 300 bit/s,
 *    an 11-bit word sent at the start of each transmission and
 *    repeated about once per second: an always-tone start bit, then
 *    nine data bits (three octal digits, ones first, each digit LSB
 *    first — so the first data bit transmitted is the LSB of the
 *    code), then one odd-parity bit over the nine data bits.  The
 *    start bit is tone in both polarities: "Inverted" complements
 *    data and parity only, which is what makes the two polarities
 *    distinguishable (the published code set contains complement
 *    pairs such as 503/274).
 *
 *  - CDCSS (GMRS 47 CFR 95.176(c) / Kenwood / Chinese-handheld family):
 *    continuous 134.4 bit/s sub-audible stream, (23,12) Golay words:
 *    nine code bits followed by a fixed "001", then eleven check bits.
 *    Opened squelches stay open while the stream is present.
 *
 * Both are matched against the same 104-code public table, in either
 * polarity ("Normal" and "Inverted").  Words are never decoded from a
 * single bit decision: DQT requires an exact 11-bit word (parity must
 * hold), CDCSS accepts Hamming distance up to 3 against the 104
 * candidate words and treats ambiguity as no-decode.
 */
class Dcs
{
public:
    enum class Framing : uint8_t
    {
        DQT,    //< 11-bit ASK word at 300 bit/s
        CDCSS,  //< 23-bit Golay stream at 134.4 bit/s
    };

    /**
     * Number of publicly assigned DCS codes (023 ... 754, octal digits).
     */
    static constexpr size_t CODE_COUNT = 104;

    /**
     * Tone frequency and nominal bit rates.
     */
    static constexpr uint16_t TONE_HZ = 1500;
    static constexpr float DQT_BITRATE = 300.0f;
    static constexpr float CDCSS_BITRATE = 134.4f;

    /**
     * Squelch hold time after the last valid DQT word, in ms.  A DQT
     * word is only sent once per transmission (repeated ~1 s), so the
     * squelch must ride through the gaps.  CDCSS stays open only while
     * consecutive words decode.
     */
    static constexpr uint16_t DQT_HOLD_MS = 1500;

    /**
     * (Re)initialise the detector for the given input sample rate.
     */
    void configure(uint32_t sampleRate, Framing framing);

    /**
     * Feed a block of input samples (signed 16 kHz-ish PCM straight from
     * the receiver AF path).
     *
     * msNow is the elapsed time in milliseconds used for hold timing;
     * the caller feeds a monotonic clock.
     */
    void feed(const int16_t *samples, size_t count, uint32_t msNow);

    /**
     * True when a word matching the given code was decoded and the hold
     * timer has not expired.
     *
     * expectInverted selects which transmit polarity opens us: a radio
     * set to code-close ("I") sends the bit-inverted word.
     *
     * CDCSS: the test is the correlation a hardware CDCSS squelch does
     * — the last received 23-bit window is compared to the EXPECTED
     * codeword (or its complement) at every cyclic alignment and must
     * come within Hamming distance 3.  Distinct codewords and both
     * polarities are then provably separated (Golay d_min=7, cyclic
     * closure), regardless of where the bit grid anchored.  DQT keeps
     * the exact-word decode: its always-tone start bit pins alignment.
     */
    bool isOpen(uint8_t codeIndex, uint32_t msNow) const
    {
        return isOpen(codeIndex, false, msNow);
    }
    bool isOpen(uint8_t codeIndex, bool expectInverted,
                uint32_t msNow) const;

    /**
     * Most recently decoded match, for diagnostics and voice prompt.
     * code is the raw 9-bit value (-1 when nothing decoded yet).
     *
     * For CDCSS this is the NEAREST table word only: the (23,12) Golay
     * code is cyclic and the stream carries no word-start marker, so a
     * word read at any grid offset is itself a valid codeword (possibly
     * complemented) for another table entry.  The squelch decision is
     * rotation-tolerant against the expected code (see isOpen()); naming
     * the true code from a continuous identical-word stream is not
     * information the bits alone carry.
     */
    struct LastMatch
    {
        int32_t code;    //< hundreds*100 + tens*10 + ones (display digits)
        bool    inverted;
        uint32_t ms;
    };
    LastMatch lastMatch() const { return last; }

    /**
     * Number of valid words decoded / squelch opens since configure()
     * — diagnostics.
     */
    uint32_t wordCount() const { return words; }
    uint32_t openCount() const { return opens; }
    uint32_t windowCount() const { return nwin; }

    /* ---- encoder side ------------------------------------------------- */

    /**
     * 11-bit DQT word for a code value: nine data bits (LSB of the ones
     * digit is the first transmitted bit, i.e. bit 0 of the returned
     * value) plus odd parity of the data bits at bit 9.
     */
    static uint16_t dqtWord(uint8_t hundreds, uint8_t tens, uint8_t ones);

    /**
     * 23-bit CDCSS codeword for a code value: nine data bits followed by
     * a fixed 001, then (23,12) Golay check bits.  The first transmitted
     * bit is bit 0 of the returned value.
     */
    static uint32_t cdcssWord(uint8_t hundreds, uint8_t tens, uint8_t ones);

    /**
     * Append one word's worth of samples of the DCS tone to buf,
     * continuing the phase of a TONE_HZ sine across calls.  In DQT
     * framing, bits are tone-on/tone-off; in CDCSS framing the tone is
     * keyed continuously per bit.  invert flips the bit values.
     *
     * rate is the sample rate, framing selects the bit rate and word
     * length, code is a 9-bit code value (digits packed as hundreds/tens/
     * ones by the caller).  Returns the number of samples written.
     */
    size_t encode(int16_t *buf, size_t max, uint32_t rate, Framing framing,
                  uint32_t word, float bitSamples, uint32_t *phaseSteps,
                  float amplitude, bool invert);

    /**
     * Table lookup: 0 ... CODE_COUNT-1 -> 023 ... 754; -1 if absent.
     */
    static int  codeIndexFromValue(int32_t value);
    static int32_t codeValueFromIndex(uint8_t index);

private:
    /* Framing parameters derived in configure(). */
    uint32_t sampleRate = 8000;
    Framing  framing    = Framing::DQT;
    float    bitSamples = 8000.0f / 300.0f;  //< samples per bit
    uint16_t wordBits   = 11;

    /* Sliding Goertzel state for TONE_HZ. */
    float coeff = 0.0f;
    float   blk[64] = {};      //< current bit-window samples
    uint16_t blkN = 0;
    float   hannTab[64] = {};  //< taper sized for the bit window
    int16_t sbuf[256] = {};    //< sample history (re-anchor pre-fill)

    /* Bit windowing. */
    float   refPower = 0.0f;   //< decision threshold power
    float   tonePower = 0.0f;  //< tracked tone level
    float   noisePower = -1.0f; //< tracked silence level; -1 = unseen

    /* Received bit stream: bit i of word search, newest at pos%DEPTH. */
    static constexpr size_t BITDEPTH = 64;
    uint8_t bits[BITDEPTH];
    float   wpow[BITDEPTH];   //< mean window power per bit, ASK verify
    size_t  pos = 0;
    size_t  nbits = 0;

    uint32_t samplePos = 0;   //< samples since configure()
    uint32_t gridRef  = 0;    //< bit-grid anchor (word onset)
    float    prevSub  = 0.0f; //< position within bit window, prev sample
    float    env2     = 0.0f; //< sample^2 envelope tracker
    bool     bitArmed = false; //< onset already snapped this burst
    float    envFloor = -1.0f;    //< ambient envelope (frozen in bursts)
    uint32_t quietSamples = 0;    //< consecutive ambient-level samples
    uint32_t quietNeed = 533;     //< word-scale quiet (configure())
    uint32_t edgeRun = 0u;     //< leaky edge counter (2.5x floor)
    uint32_t lastMatchBits = 0; //< nbits at last successful word match
    uint32_t lastDriftBits = 0; //< nbits at last CDCSS grid step
    uint32_t zeroRun = 0;       //< consecutive silent bit windows

    uint32_t nwin = 0;      //< bit windows elapsed (diagnostics)
    uint32_t words = 0;
    uint32_t opens = 0;
    int32_t  openCode = -1;    //< last matching 9-bit value + polarity bias
    bool     openInverted = false;
    uint32_t openMs = 0;
    uint32_t cdcRaw = 0;       //< last 23 decision bits, oldest in bit 0 (CDCSS)
    uint32_t cdcMs = 0;        //< ms of the window that produced cdcRaw
    bool     cdcSeen = false;  //< a tone-gated CDCSS window ever happened
    LastMatch last = {-1, false, 0};

    void considerWord(uint32_t msNow);
    void prefillFromGrid();  //< refill blk[] from history after re-anchor
    bool verifyTone(uint32_t word, uint32_t candidate);
    uint8_t verifyPh = 0;   //< slice being verified (wpow indexing)
    float verifyScore = 0.0f; //< total claimed-window energy of a pass
};

#endif
