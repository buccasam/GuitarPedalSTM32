// Chorus: one modulated delay with feedback, thick and simple.
//
// Name: Chorus
// Groups: Modulation
// Source: DaisySP
// Upstream: https://github.com/electro-smith/DaisySP (Source/Effects/chorus.h)
// License: MIT
//
// Parameters:
//   rate      0.05..5 Hz
//   depth     0..1
//   delay     1..50 ms   Long values double the note
//   feedback  0..0.95    Towards a flanger
#pragma once

#include "Effects/chorus.h"
#include "lib/Module.h"

class DsChorus : public Effect {
public:
    using Effect::Effect;

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    daisysp::ChorusEngine fx_;
};
