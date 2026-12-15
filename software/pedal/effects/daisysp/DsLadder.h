// Ladder Filter: the Moog-style transistor ladder, with drive and a resonance that sings by itself.
//
// Name: Ladder Filter
// Groups: EQ & Filters
// Source: DaisySP
// Upstream: https://github.com/electro-smith/DaisySP (Source/Filters/ladder.h)
// License: MIT
//
// Parameters:
//   mode   LP24..HP12     Low, band or high-pass, 24 or 12 dB/oct
//   freq   20..16000 Hz   Cutoff
//   res    0..1.8         Resonance; it oscillates from about 1
//   drive  0..4           How hard the input hits the filter
//   body   0..0.5         Puts back the lows that resonance takes away
#pragma once

#include "Filters/ladder.h"
#include "lib/Module.h"

class DsLadder : public Effect {
public:
    using Effect::Effect;

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    daisysp::LadderFilter fx_;
};
