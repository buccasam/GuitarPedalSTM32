// Sums two signals with a gain each: out = a * gainA + b * gainB.
//
// Parameters:
//   gainA, gainB  -60..+12 dB   -60 dB means off
//
// Gain changes ramp across one block, so moving them doesn't click.
#pragma once

#include "lib/Module.h"

class Mixer : public Module {
public:
    using Module::Module;

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

    // out may be a or b.
    void Process(const float *a, const float *b, float *out, size_t frames);

private:
    float targetA_ = 1.0f, targetB_ = 1.0f;  // Linear gains wanted
    float gainA_ = 1.0f, gainB_ = 1.0f;      // Linear gains at the end of the last block
    bool  primed_ = false;                   // First Update jumps straight to the targets
};
