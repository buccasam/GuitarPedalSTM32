// Reverb: the lush, modulated reverb of Csound (reverbsc), from a room to endless.
//
// Name: Reverb
// Groups: Reverb
// Source: DaisySP
// Upstream: https://github.com/electro-smith/DaisySP-LGPL (Source/Effects/reverbsc.h)
// License: LGPL-2.1
//
// Uses 396 KB of RAM.
//
// Parameters:
//   time  0..0.99        Decay: 0.6 is a room, 0.9 a hall, above that a wash
//   tone  500..18000 Hz   Its highs: lower is darker
#pragma once

#include "daisysp-lgpl/Effects/reverbsc.h"
#include "lib/Module.h"

class DsReverb : public Effect {
public:
    using Effect::Effect;

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    daisysp::ReverbSc fx_;
};
