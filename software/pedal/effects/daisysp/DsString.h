// Sympathetic String: a tuned string that rings along with the guitar, like a sitar's.
//
// Name: Sympathetic String
// Groups: Ambient
// Source: DaisySP
// Upstream: https://github.com/electro-smith/DaisySP (Source/PhysicalModeling/KarplusString.h)
// License: MIT
//
// Parameters:
//   freq     50..1000 Hz   Its pitch
//   bright   0..1
//   damping  0..1          Short to endless
//   bend     -1..1         A curved bridge (buzz) below 0, a stiff string (piano, bell) above
//   level    -48..0 dB
#pragma once

#include "PhysicalModeling/KarplusString.h"
#include "lib/Module.h"
#include "lib/dsp/DbGain.h"

class DsString : public Effect {
public:
    using Effect::Effect;

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    daisysp::String fx_;
    DbGain level_;
    float  gain_ = 1.0f;
};
