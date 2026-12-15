// Flanger: a short sweeping delay fed back on itself.
//
// Name: Flanger
// Groups: Modulation
// Source: DaisySP
// Upstream: https://github.com/electro-smith/DaisySP (Source/Effects/flanger.h)
// License: MIT
//
// Parameters:
//   rate      0.05..5 Hz
//   depth     0..1
//   delay     0.1..7 ms
//   feedback  0..0.95   More: a sharper jet sound
#pragma once

#include "Effects/flanger.h"
#include "lib/Module.h"

class DsFlanger : public Effect {
public:
    using Effect::Effect;

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    daisysp::Flanger fx_;
};
