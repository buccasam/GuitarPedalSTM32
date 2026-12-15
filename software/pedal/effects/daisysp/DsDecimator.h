// Decimator: lower sample rate and fewer bits, for lo-fi digital grit.
//
// Name: Decimator
// Groups: Tape & Lo-Fi, Drive
// Source: DaisySP
// Upstream: https://github.com/electro-smith/DaisySP (Source/Effects/decimator.h)
// License: MIT
//
// Parameters:
//   rate    0..1   Sample rate reduction
//   crush   0..1   Bit reduction
//   smooth  off, on   Gentler steps at few bits
#pragma once

#include "Effects/decimator.h"
#include "lib/Module.h"

class DsDecimator : public Effect {
public:
    using Effect::Effect;

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    daisysp::Decimator fx_;
};
