// Reverb: Clouds' reverb: a dense, slowly shimmering hall in little memory.
//
// Name: Reverb (Mutable)
// Groups: Reverb, Ambient
// Source: Mutable Instruments
// Upstream: https://github.com/pichenettes/eurorack (clouds/dsp/fx/reverb.h)
// License: MIT
//
// Its memory is 12-bit in the original; float here, as that lost some of a quiet guitar. Uses 66 KB of RAM.
//
// Parameters:
//   time       0..0.98   Short to nearly endless
//   diffusion  0..0.75   Separate echoes to a smooth wash
//   tone       0.1..1    Dark to bright
#pragma once

#include "lib/Module.h"
#include "lib/Renew.h"

class MiReverb : public Effect {
public:
    using Effect::Effect;

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    Storage<66 * 1024> state_;
};
