// Wavefolder: peaks fold back on themselves instead of clipping: metallic, synth-like harmonics.
//
// Name: Wavefolder
// Groups: Drive
// Source: DaisySP
// Upstream: https://github.com/electro-smith/DaisySP (Source/Effects/wavefolder.h)
// License: MIT
//
// Parameters:
//   gain    1..30         How many times the wave folds
//   offset  -1..1         Off centre: adds even harmonics
//   level   -24..12 dB    After the folds
#pragma once

#include "Effects/wavefolder.h"
#include "lib/Module.h"
#include "lib/dsp/DbGain.h"

class DsWavefolder : public Effect {
public:
    using Effect::Effect;

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    daisysp::Wavefolder fx_;
    DbGain level_;
    float  gain_ = 1.0f, dc_ = 0.0f;
};
