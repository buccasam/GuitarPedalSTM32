// SoftClip: smooth saturation with an adjustable curve.
//
// Name: Soft Clip
// Groups: Drive
//
//   y = x / (1 + |x|^k)^(1/k)
//
// Small signals pass at unity gain for any k; loud ones approach +-1. k sets how sharply the curve bends:
// 1 is very soft, 2.75 is within 2% of tanh, 10 is close to a hard clip.
//
// Parameters:
//   drive     0..40 dB    Input gain: how hard the curve is pushed
//   bias      -1..1       Shifts the driven signal up or down before the curve, so one side clips sooner
//                         than the other: asymmetric clipping (even harmonics, a "tube" edge). 0 = symmetric.
//                         1 is the curve's knee: at drive 0 dB a +-1 signal then only clips on one side
//   hardness  1..10       k above. Default 2.75 (tanh-like)
//   level     -40..+6 dB  Output gain
//
// With a bias, the curve's output at the bias point is taken off (silence stays silence) and a 10 Hz
// DC blocker removes the offset that asymmetric clipping leaves; at bias 0 neither runs.
//
// Cost: two powf calls per sample (about 10% of the pedal's CPU budget); k = 1 and k = 2 use cheaper
// formulas. No oversampling, so very high drive with high hardness adds some aliasing.
#pragma once

#include "lib/Module.h"
#include "lib/dsp/DbGain.h"

class SoftClip : public Effect {
public:
    using Effect::Effect;

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    float k_ = 2.75f, invK_ = 1.0f / 2.75f;
    float driveTarget_ = 1.0f, levelTarget_ = 1.0f;  // Linear gains wanted
    DbGain driveDb_, levelDb_;
    float drive_ = 1.0f, level_ = 1.0f;              // Linear gains at the end of the last block
    float biasTarget_ = 0.0f, bias_ = 0.0f;          // Added after the drive
    float offTarget_ = 0.0f, off_ = 0.0f;            // The curve's output at the bias: taken off
    float dcCoeff_ = 0.999f;                         // DC blocker pole (10 Hz)
    float dcX_ = 0.0f, dcY_ = 0.0f;                  // DC blocker state
    bool  dcOn_ = false;                             // Runs while there's a bias, and until it settles
    bool  primed_ = false;                           // First Update jumps straight to the targets
};
