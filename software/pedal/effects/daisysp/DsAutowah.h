// Autowah: a wah pedal that opens by itself, with how hard you pick.
//
// Name: Autowah
// Groups: EQ & Filters
// Source: DaisySP
// Upstream: https://github.com/electro-smith/DaisySP (Source/Effects/autowah.h)
// License: MIT
//
// Parameters:
//   wah    0..1  How much of the sound goes through the wah
//   level  0..1  The wah's level
#pragma once

#include "Effects/autowah.h"
#include "lib/Module.h"

class DsAutowah : public Effect {
public:
    using Effect::Effect;

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    daisysp::Autowah fx_;
};
