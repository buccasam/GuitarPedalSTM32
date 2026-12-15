// Tremolo: the volume follows an oscillator of five shapes.
//
// Name: Tremolo
// Groups: Modulation
// Source: DaisySP
// Upstream: https://github.com/electro-smith/DaisySP (Source/Effects/tremolo.h)
// License: MIT
//
// Parameters:
//   rate   0.1..20 Hz
//   depth  0..1
//   shape  sine, triangle, saw, ramp, square
#pragma once

#include "Effects/tremolo.h"
#include "lib/Module.h"

class DsTremolo : public Effect {
public:
    using Effect::Effect;

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    daisysp::Tremolo fx_;
};
