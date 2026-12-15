// State Variable Filter: one resonant filter with five shapes.
//
// Name: State Variable Filter
// Groups: EQ & Filters
// Source: DaisySP
// Upstream: https://github.com/electro-smith/DaisySP (Source/Filters/svf.h)
// License: MIT
//
// Parameters:
//   mode   low, high, band, notch, peak
//   freq   20..15000 Hz   Cutoff (it reaches a third of the sample rate)
//   res    0..0.95        Resonance
//   drive  0..10          Grit in the resonance
#pragma once

#include "Filters/svf.h"
#include "lib/Module.h"

class DsSvf : public Effect {
public:
    using Effect::Effect;

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    daisysp::Svf fx_;
    int mode_ = 0;
};
