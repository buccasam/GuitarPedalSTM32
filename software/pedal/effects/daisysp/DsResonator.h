// Resonator: a tuned body (glass, bell, plate) that the guitar strikes.
//
// Name: Resonator
// Groups: Ambient, EQ & Filters
// Source: DaisySP
// Upstream: https://github.com/electro-smith/DaisySP (Source/PhysicalModeling/resonator.h)
// License: MIT
//
// Parameters:
//   freq       40..2000 Hz   Its pitch
//   structure  0..1          Harmonic like a string, to clangy like a bell
//   bright     0..1          How much of the top rings
//   damping    0..1          Long ring to short
//   level      -48..0 dB
#pragma once

#include "PhysicalModeling/resonator.h"
#include "lib/Module.h"
#include "lib/dsp/DbGain.h"

class DsResonator : public Effect {
public:
    using Effect::Effect;

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    daisysp::Resonator fx_;
    DbGain level_;
    float  gain_ = 1.0f;
};
