// Limiter: turns everything up and catches the peaks before they clip.
//
// Name: Limiter
// Groups: Dynamics
// Source: DaisySP
// Upstream: https://github.com/electro-smith/DaisySP (Source/Dynamics/limiter.h)
// License: MIT
//
// Parameters:
//   gain  0..36 dB   Into the limiter: more is louder and flatter
#pragma once

#include "Dynamics/limiter.h"
#include "lib/Module.h"
#include "lib/dsp/DbGain.h"

class DsLimiter : public Effect {
public:
    using Effect::Effect;

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    daisysp::Limiter fx_;
    DbGain db_;
    float  gain_ = 1.0f;
};
