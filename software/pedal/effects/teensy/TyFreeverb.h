// Freeverb: the classic free reverb, as in the Teensy audio library: eight combs and four allpasses.
//
// Name: Freeverb
// Groups: Reverb
// Source: Teensy
// Upstream: https://github.com/PaulStoffregen/Audio (effect_freeverb.cpp)
// License: MIT (rewritten for this engine)
//
// In floating point, where the original has 16-bit integers.
//
// Parameters:
//   size     0..1   Room size: how long it rings
//   damping  0..1   Darker
#pragma once

#include "lib/Module.h"

class TyFreeverb : public Effect {
public:
    using Effect::Effect;

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    static constexpr int kCombs = 8, kAllpasses = 4;
    float  mem_[13701] = {};  // Every line, one after another
    size_t at_[kCombs + kAllpasses] = {};
    float  low_[kCombs] = {};
    float  feedback_ = 0.84f, damp_ = 0.2f;
};
