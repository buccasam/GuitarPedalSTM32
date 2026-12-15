// Rectifier: full-wave rectifier, the classic octave-up fuzz, with an octave-down mode.
//
// Name: Rectifier
// Groups: Drive, Pitch
//
//   u = lowpass(x) + bias * peak
//   y = |u|                                  (round off)
//   y = |u| + (exp(-k|u|) - 1) / k           (round on)
//   y = y * s                                (octave down: s flips between +1 and -1 once per cycle)
//
// A sine's halves go up down up down. Octave up flips every bottom half: up up up up, twice the pitch.
// Octave down flips every second pair instead: up up down down, which repeats every two cycles, half the
// pitch (the "octave divider" of analog octave pedals). The down halves use the mirror image of the
// rounded curve. s changes as the wave comes up through zero, where y is 0, so there's no jump; it only
// counts a cycle once the wave has dipped below zero by 10% of the note's peak, so small wiggles near
// zero don't. The pre low-pass matters even more here: an extra zero crossing (from a strong harmonic)
// counts as an extra cycle and scrambles the pattern.
// The rounded curve is flat at zero instead of a
// sharp V, so the notch where the wave flips is smoothed over and the top end is softer; far from zero
// it follows |u| (less a constant 1/k, which the DC blocker removes). Steepness k sets how far the
// rounding reaches: a signal much smaller than 1/k is rounded away (it comes out quieter, close to
// k u^2 / 2), one much bigger is barely touched.
//
// A flip only gives a clean octave when the wave's bottom half mirrors its top half, as a sine's does.
// A guitar note's strong 2nd harmonic breaks that, so the flipped wave still repeats at the original
// pitch (about half octave, half original). The pre low-pass rounds the note towards a sine first: set
// it just below the notes you play (a 330 Hz note through 300 Hz comes out 99% octave). Notes well above
// it come out quieter. This is why analog octave fuzzes want the neck pickup and the tone rolled off.
//
// Parameters:
//   octave up/down     Up: up up up up. Down: up up down down (with invert: down down up up)
//   bias   -1..1       Offset before the flip, as a share of the note's peak (a follower tracks it: 1 ms
//                      up, 200 ms down), so it does the same whether you play soft or hard, and adds
//                      nothing in silence. 0 = both halves flip the same (cleanest octave). Away from 0
//                      one half gets bigger than the other, so the original pitch comes back in;
//                      at +-1 nothing flips at all
//   pre    80..20k Hz  Low-pass before the flip (24 dB/oct). 20k = off
//   round  off/on      Exponential rounding of the corner at zero
//   steep  2..500      k above: higher is a sharper corner (closer to plain |u|). Default 100. Low values
//                      squash quiet notes, and the pre low-pass makes notes quieter, so they can drop out
//   invert off/on      Flips the result upside down (down instead of up). Off by default
//   freq   200..20k Hz Low-pass at the end (24 dB/oct), to tame the buzz the flip adds
//   level  -20..+20 dB Output gain. Rectifying a sine leaves about 40% of its level at the octave, so
//                      the default +6 dB brings it back near the input level. Octave down keeps the
//                      whole level, so it's taken down 6 dB inside: both modes come out about as loud
//
// The common mix parameter blends the original back in. A 10 Hz DC blocker takes off the offset the
// flip leaves (a rectified wave sits above zero). Cost: one expf per sample with round on.
#pragma once

#include "lib/Module.h"
#include "lib/dsp/Biquad.h"
#include "lib/dsp/DbGain.h"

class Rectifier : public Effect {
public:
    using Effect::Effect;

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    float sampleRate_ = 48000.0f;
    bool  downTarget_ = false;                 // Octave down mode wanted
    float fade_ = 0.0f, fadeStep_ = 0.0004f;   // 0 = octave up, 1 = down; crossfades over 50 ms
    float flip_ = 1.0f;                        // Octave down: sign of the current pair of halves
    bool  armed_ = false;                      // Octave down: the wave has dipped below zero this cycle
    bool  round_ = true;
    float sign_ = 1.0f;                        // -1 when inverted
    float k_ = 100.0f, invK_ = 1.0f / 100.0f;
    float biasTarget_ = 0.0f, bias_ = 0.0f;    // Share of the peak added before the flip, ramped
    float env_ = 0.0f;                         // Peak follower on the (pre-filtered) input
    float envAttack_ = 0.02f, envRelease_ = 0.9999f;
    float levelTarget_ = 2.0f, level_ = 2.0f;  // Linear output gain, ramped
    DbGain levelDb_;
    float freq_ = -1.0f;                       // Low-pass frequency the filter is set to
    BiquadCascade lowpass_;
    float pre_ = -1.0f;                        // Pre low-pass frequency (kPreOff and up = off)
    BiquadCascade prefilter_;
    float dcCoeff_ = 0.999f;                   // DC blocker pole (10 Hz)
    float dcX_ = 0.0f, dcY_ = 0.0f;            // DC blocker state
    bool  primed_ = false;                     // First Update jumps straight to the targets
};
