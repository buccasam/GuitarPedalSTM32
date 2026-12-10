// SoftClip: smooth saturation with an adjustable curve.
//
//   y = x / (1 + |x|^k)^(1/k)
//
// Small signals pass at unity gain for any k; loud ones approach +-1. k sets how sharply the curve bends:
// 1 is very soft, 2.75 is within 2% of tanh, 10 is close to a hard clip.
//
// Parameters:
//   drive     0..40 dB    Input gain: how hard the curve is pushed
//   hardness  1..10       k above. Default 2.75 (tanh-like)
//   level     -40..+6 dB  Output gain
//
// Cost: two powf calls per sample (about 10% of the pedal's CPU budget); k = 1 and k = 2 use cheaper
// formulas. No oversampling, so very high drive with high hardness adds some aliasing.
#pragma once

#include "lib/Module.h"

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
    float drive_ = 1.0f, level_ = 1.0f;              // Linear gains at the end of the last block
    bool  primed_ = false;                           // First Update jumps straight to the targets
};
