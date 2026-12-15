// Parametric EQ: three bands to boost or cut, each where and as wide as you like.
//
// Name: Parametric EQ
// Groups: EQ & Filters
// Source: DaisySeedProjects
// Upstream: https://github.com/bkshepherd/DaisySeedProjects (Software/GuitarPedal/Effect-Modules/peq_module.cpp)
// License: MIT (rewritten for this engine)
//
// Parameters:
//   lowFreq   35..500 Hz
//   lowGain   -15..15 dB
//   lowQ      0.4..6         Higher is narrower
//   midFreq   250..5000 Hz
//   midGain   -15..15 dB
//   midQ      0.4..6
//   highFreq  1000..18000 Hz
//   highGain  -15..15 dB
//   highQ     0.4..6
#pragma once

#include "lib/Module.h"
#include "lib/dsp/Biquad.h"

class BkParametricEq : public Effect {
public:
    using Effect::Effect;

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    Biquad band_[3];
    float  set_[9] = {};  // What the bands are set to: each one's freq, gain, Q
    float  sampleRate_ = 48000.0f;
};
