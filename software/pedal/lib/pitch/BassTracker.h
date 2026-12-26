// BassTracker: one note's pitch, as soon as it can be known, for bass (and anything low and monophonic).
//
// A note's pitch can't be known before one period of it has been heard (24 ms for a bass's low E), and block
// detectors (lib/pitch/PitchDetector) wait for a window of two or more periods, then a hop. This one looks
// again at every analysis sample, so it answers about a period and a few ms after the note is plucked.
//
// How: the input is band-limited and decimated to ~6 kHz. For every candidate period T it keeps, as running
// sums, how different the latest W(T) samples are from the W(T) samples one period T before them, and how much
// energy both hold: McLeod's normalized square difference, n(T) = 1 - diff / energy, 1 for a perfect repeat
// (McLeod & Wyvill, 2005). W(T) = max(span x T, minspan): a fixed few ms works best on bass (a fraction of a
// short period is too little to tell a period from a harmonic's). Each update is O(1) per T: a full scan of every
// period every analysis sample is ~2M multiply-adds a second.
//
// The period is the first peak of n (shortest T) that reaches `pick` x the highest peak and `clarity`; a
// parabola through it gives the fraction. A period's multiples repeat too, so the shortest near-best one is the
// note, which also stops a strong 2nd harmonic reading as an octave up as long as the odd harmonics differ.
//
// Plucks: a jump in the level above 800 Hz (the attack's click; onset dB over 1 ms, against the loudest 1 ms of
// the 4-36 ms before, a low note's period and more) is a new note. From then on only comparisons wholly after it count (T + W(T) since the
// pluck, after `settle` ms for the attack to pass), so the old note can't linger and the new one is answered
// as soon as its own samples allow: short periods first. The held note is cleared at a pluck (Midi() -1,
// LastMidi() keeps it), so a synth knows to wait or to cover the gap.
//
// Held note: after a pluck, the first reading that stays within 0.6 semitone of itself for `steady` ms is taken.
// Readings within 0.6 semitone of the held note are followed directly (bends, vibrato, slides); a different note
// without a pluck (legato, or a misreading) must last `change` ms. While a note is held its period is preferred
// when it still repeats nearly as well as the best (`keep`), which stops octave flicker. The held note survives
// `hold` ms without readings.
//
// Header only, no allocation after Init (buffers sized for 48 kHz and below decimating to ~6 kHz), no HAL.
#pragma once

#include <cmath>
#include <cstddef>
#include <cstring>

#include "lib/dsp/Biquad.h"

struct BassTrackerConfig {
    float lowHz = 38.0f;      // Lowest note: just under a 4-string's low E (41.2 Hz). 30 for a 5-string's low B
    float highHz = 420.0f;    // Highest fundamental followed
    float span = 0.0f;        // W(T) = span x T ...
    float minSpanMs = 8.0f;   // ... but never less than this
    float clarity = 0.8f;     // n(T) a period needs, 0..1
    float pick = 0.9f;        // The shortest peak within this share of the best is the period
    float gateDb = -55.0f;    // Below this level (the compared samples' RMS, dBFS) nothing is reported
    float onsetDb = 6.0f;     // A pluck: the level above 800 Hz jumping this much (0: no pluck detection)
    float settleMs = 2.0f;    // After a pluck, ignore this long (the attack itself)
    float steadyMs = 2.0f;    // After a pluck, the first note must read the same this long to be taken
    float changeMs = 2.0f;    // A different note without a pluck (legato, or a misreading) must read this long
    float keep = 0.75f;       // While a note is held, its period wins if its peak reaches this share of the best (>1: off)
    float holdMs = 30.0f;     // The held note survives this long without readings
};

class BassTracker {
public:
    static constexpr int kMaxTau = 200;  // Analysis samples: 38 Hz at 7.6 kHz
    static constexpr int kBuf = 1024;    // History: the longest period + its window, with room; a power of 2

    void Init(float inputRate, const BassTrackerConfig &cfg)
    {
        cfg_ = cfg;
        dec_ = (int) floorf(inputRate / 6000.0f + 0.5f);
        if (dec_ < 1) dec_ = 1;
        rate_ = inputRate / (float) dec_;
        // Anti-alias: 36 dB/oct at 0.2 x the analysis rate; a high-pass for DC and rumble
        lp_.Set(FilterType::Lowpass, 0.2f * rate_, 0.707f, 3, inputRate);
        hp_.Set(FilterType::Highpass, 0.6f * cfg_.lowHz, 0.707f, inputRate);
        click_.Set(FilterType::Highpass, 800.0f, 0.707f, inputRate);
        lp_.Reset();
        hp_.Reset();
        click_.Reset();
        tauMin_ = (int) floorf(rate_ / cfg_.highHz);
        if (tauMin_ < 2) tauMin_ = 2;
        tauMax_ = (int) ceilf(rate_ / cfg_.lowHz) + 1;
        if (tauMax_ > kMaxTau - 2) tauMax_ = kMaxTau - 2;
        int minW = (int) ceilf(cfg_.minSpanMs * 0.001f * rate_);
        for (int t = 0; t <= tauMax_ + 1; t++) {
            int w = (int) ceilf(cfg_.span * (float) t);
            w_[t] = w < minW ? minW : w;
        }
        memset(x_, 0, sizeof(x_));
        memset(p_, 0, sizeof(p_));
        memset(d_, 0, sizeof(d_));
        memset(n_, 0, sizeof(n_));
        pos_ = 0;
        phase_ = 0;
        raw_ = midi_ = last_ = cand_ = -1.0f;
        candCount_ = missCount_ = 0;
        clarityNow_ = 0.0f;
        gate_ = powf(10.0f, cfg_.gateDb / 10.0f);  // On mean square
        refresh_ = tauMin_;
        steadyN_ = (int) ceilf(cfg_.steadyMs * 0.001f * rate_);
        changeN_ = (int) ceilf(cfg_.changeMs * 0.001f * rate_);
        holdN_ = (int) ceilf(cfg_.holdMs * 0.001f * rate_);
        settleN_ = (int) ceilf(cfg_.settleMs * 0.001f * rate_);
        since_ = 1 << 20;
        // Plucks: 1 ms blocks of the level above 800 Hz
        blockLen_ = (int) (inputRate * 0.001f);
        if (blockLen_ < 1) blockLen_ = 1;
        blockSum_ = 0.0f;
        blockN_ = 0;
        memset(blocks_, 0, sizeof(blocks_));
        blockPos_ = 0;
        refractory_ = 0;
        onset_ = false;
        onsetRatio_ = powf(10.0f, cfg_.onsetDb / 10.0f);
    }

    // One input sample. True when an analysis sample was taken (every Decimation() inputs): Midi() is new
    bool Push(float in)
    {
        onset_ = false;
        if (cfg_.onsetDb > 0.0f) DetectPluck(in);
        float y = hp_.Process(lp_.Process(in));
        if (++phase_ < dec_) return false;
        phase_ = 0;
        Step(y);
        return true;
    }

    float Midi() const { return midi_; }           // The held note, fractional MIDI; -1 none (or not yet)
    float Raw() const { return raw_; }             // This analysis sample's reading, before the held filter; -1 none
    float LastMidi() const { return last_; }       // The last note held, even after a pluck cleared it
    bool  Onset() const { return onset_; }         // A pluck was detected at this input sample
    float SincePluckMs() const { return 1000.0f * (float) since_ / rate_; }
    float Clarity() const { return clarityNow_; }  // n at the period found (0 when none)
    float Rate() const { return rate_; }
    int   Decimation() const { return dec_; }
    const float *Nsdf() const { return n_; }       // n(T), T = 0..TauMax(), for tools
    int   TauMax() const { return tauMax_; }

    static float Hz(float midi) { return midi < 0.0f ? 0.0f : 440.0f * exp2f((midi - 69.0f) / 12.0f); }

private:
    float  At(int ago) const { return x_[(pos_ - ago) & (kBuf - 1)]; }
    double P(int ago) const { return p_[(pos_ - ago) & (kBuf - 1)]; }

    void DetectPluck(float in)
    {
        const float h = click_.Process(in);
        blockSum_ += h * h;
        if (++blockN_ < blockLen_) return;
        const float level = blockSum_ / (float) blockN_;
        blockSum_ = 0.0f;
        blockN_ = 0;
        // The loudest 1 ms block of the 4..36 ms before this one: longer than a low B's period, whose waveform's
        // sharp corners put a click of their own in once a period
        float before = 0.0f;
        for (int k = 4; k <= 36; k++) {
            const float b = blocks_[(blockPos_ - k + 1 + kBlocks) % kBlocks];
            if (b > before) before = b;
        }
        blockPos_ = (blockPos_ + 1) % kBlocks;
        blocks_[blockPos_] = level;
        if (refractory_ > 0) {
            refractory_--;
            return;
        }
        if (level > 1e-9f && level > onsetRatio_ * (before + 1e-12f)) {
            onset_ = true;
            since_ = 0;
            refractory_ = 30;  // ms
            if (midi_ >= 0.0f) last_ = midi_;
            midi_ = -1.0f;
            cand_ = -1.0f;
            candCount_ = 0;
        }
    }

    void Step(float y)
    {
        pos_ = (pos_ + 1) & (kBuf - 1);
        x_[pos_] = y;
        p_[pos_] = p_[(pos_ - 1) & (kBuf - 1)] + (double) y * y;
        if (since_ < (1 << 20)) since_++;

        // Running differences: add the newest pair, drop the pair that left the window
        for (int t = tauMin_; t <= tauMax_ + 1; t++) {
            const int w = w_[t];
            const float a = y - At(t), b = At(w) - At(w + t);
            d_[t] += (double) a * a - (double) b * b;
        }
        // Rounding drifts: work one period's sum out exactly each step, in turn
        {
            const int t = refresh_, w = w_[t];
            double s = 0.0;
            for (int j = 0; j < w; j++) {
                const float a = At(j) - At(j + t);
                s += (double) a * a;
            }
            d_[t] = s;
            if (++refresh_ > tauMax_ + 1) refresh_ = tauMin_;
        }
        // Keep the prefix sums small: only their differences are used
        if (p_[pos_] > 1e6) {
            const double base = p_[pos_];
            for (double &v : p_) v -= base;
        }

        // The periods whose comparison lies wholly after the last pluck (and its settling)
        int top = tauMax_;
        const int usable = since_ - settleN_;
        while (top >= tauMin_ && top + w_[top] > usable) top--;

        // n(T), then its peaks
        for (int t = tauMin_; t <= tauMax_ + 1; t++) {
            const int w = w_[t];
            const double e = (P(0) - P(w)) + (P(t) - P(t + w));
            n_[t] = e > 1e-12 ? (float) (1.0 - d_[t] / e) : 0.0f;
        }
        const int    w0 = w_[tauMin_];
        const double level = (P(0) - P(w0)) / (double) w0;
        float best = 0.0f;
        // A peak needs its right neighbour usable too
        for (int t = tauMin_ + 1; t < top; t++) {
            if (n_[t] > best && n_[t] >= n_[t - 1] && n_[t] >= n_[t + 1]) best = n_[t];
        }
        raw_ = -1.0f;
        clarityNow_ = 0.0f;
        if (level >= gate_ && best >= cfg_.clarity) {
            int found = -1;
            // The held note's period first, if it still repeats nearly as well as anything (no octave flicker)
            if (midi_ >= 0.0f) {
                const float th = rate_ / Hz(midi_);
                const int lo = (int) floorf(0.94f * th), hi = (int) ceilf(1.06f * th);
                for (int t = lo < tauMin_ + 1 ? tauMin_ + 1 : lo; t <= hi && t < top; t++) {
                    if (n_[t] >= cfg_.keep * best && n_[t] >= n_[t - 1] && n_[t] >= n_[t + 1] &&
                        (found < 0 || n_[t] > n_[found])) {
                        found = t;
                    }
                }
                // But not an octave too low: if half the period repeats nearly as well, that's the note
                if (found >= 0) {
                    const int hlo = (int) floorf(0.47f * (float) found), hhi = (int) ceilf(0.53f * (float) found);
                    int half = -1;
                    for (int t = hlo < tauMin_ + 1 ? tauMin_ + 1 : hlo; t <= hhi; t++) {
                        if (n_[t] >= cfg_.pick * n_[found] && n_[t] >= n_[t - 1] && n_[t] >= n_[t + 1] &&
                            (half < 0 || n_[t] > n_[half])) {
                            half = t;
                        }
                    }
                    if (half >= 0) found = half;
                }
            }
            const float want = cfg_.pick * best;
            for (int t = tauMin_ + 1; found < 0 && t < top; t++) {
                if (n_[t] >= want && n_[t] >= n_[t - 1] && n_[t] >= n_[t + 1]) found = t;
            }
            if (found >= 0) {
                const float a = n_[found - 1], b = n_[found], c = n_[found + 1];
                const float den = a - 2.0f * b + c;
                const float shift = den < 0.0f ? 0.5f * (a - c) / den : 0.0f;
                raw_ = 69.0f + 12.0f * log2f(rate_ / ((float) found + shift) / 440.0f);
                clarityNow_ = b;
            }
        }
        Hold();
    }

    void Hold()
    {
        if (raw_ < 0.0f) {
            if (midi_ >= 0.0f && ++missCount_ >= holdN_) {
                last_ = midi_;
                midi_ = -1.0f;
            }
            candCount_ = 0;
            return;
        }
        missCount_ = 0;
        if (midi_ >= 0.0f && fabsf(raw_ - midi_) < 0.6f) {
            midi_ = raw_;
            candCount_ = 0;
            return;
        }
        if (candCount_ > 0 && fabsf(raw_ - cand_) < 0.6f) {
            candCount_++;
        } else {
            cand_ = raw_;
            candCount_ = 1;
        }
        if (candCount_ >= (midi_ >= 0.0f ? changeN_ : steadyN_)) {
            midi_ = raw_;
            last_ = raw_;
            candCount_ = 0;
        }
    }

    static constexpr int kBlocks = 40;

    BassTrackerConfig cfg_;
    BiquadCascade lp_;
    Biquad hp_, click_;
    int    dec_ = 8, phase_ = 0;
    float  rate_ = 6000.0f;
    int    tauMin_ = 2, tauMax_ = 2, refresh_ = 2;
    int    w_[kMaxTau] = {};
    float  x_[kBuf] = {};
    double p_[kBuf] = {};
    double d_[kMaxTau] = {};
    float  n_[kMaxTau] = {};
    int    pos_ = 0;
    float  raw_ = -1.0f, midi_ = -1.0f, last_ = -1.0f, cand_ = -1.0f, clarityNow_ = 0.0f;
    int    candCount_ = 0, missCount_ = 0, steadyN_ = 1, changeN_ = 1, holdN_ = 1, settleN_ = 0;
    int    since_ = 1 << 20;  // Analysis samples since the last pluck
    float  gate_ = 1e-6f;
    // Plucks
    int    blockLen_ = 48, blockN_ = 0, blockPos_ = 0, refractory_ = 0;
    float  blockSum_ = 0.0f, onsetRatio_ = 8.0f;
    float  blocks_[kBlocks] = {};
    bool   onset_ = false;
};
