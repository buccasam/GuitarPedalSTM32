// Ensemble: Rings' string-machine chorus: three voices, each swaying slowly and quickly at once.
//
// Name: Ensemble (Mutable)
// Groups: Modulation
// Source: Mutable Instruments
// Upstream: https://github.com/pichenettes/eurorack (rings/dsp/fx/ensemble.h)
// License: MIT
//
// Uses 9 KB of RAM, and 20 KB of flash for a sine table.
//
// Parameters:
//   amount  0..1   How much of it
//   depth   0..1   How far the voices sway
#pragma once

#include "lib/Module.h"
#include "lib/Renew.h"

class MiEnsemble : public Effect {
public:
    using Effect::Effect;

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    Storage<9 * 1024> state_;
};
