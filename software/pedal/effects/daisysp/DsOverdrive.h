// Overdrive: soft clipping that keeps its level as you turn up the drive.
//
// Name: Overdrive
// Groups: Drive
// Source: DaisySP
// Upstream: https://github.com/electro-smith/DaisySP (Source/Effects/overdrive.h)
// License: MIT
//
// Parameters:
//   drive  0..1          Clean to saturated
//   level  -36..6 dB     After the drive
#pragma once

#include "Effects/overdrive.h"
#include "lib/Module.h"
#include "lib/dsp/DbGain.h"

class DsOverdrive : public Effect {
public:
    using Effect::Effect;

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    daisysp::Overdrive fx_;
    DbGain level_;
    float  gain_ = 1.0f;
};
