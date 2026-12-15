// Compressor: the usual controls, with a smooth, clean sound.
//
// Name: Compressor
// Groups: Dynamics
// Source: DaisySP
// Upstream: https://github.com/electro-smith/DaisySP-LGPL (Source/Dynamics/compressor.h)
// License: LGPL-2.1
//
// Parameters:
//   thresh   -60..0 dB     Where it starts
//   ratio    1..40          How hard it holds down what is over that
//   attack   1..500 ms
//   release  10..5000 ms
//   makeup   0..36 dB       Level after
#pragma once

#include "daisysp-lgpl/Dynamics/compressor.h"
#include "lib/Module.h"

class DsCompressor : public Effect {
public:
    using Effect::Effect;

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    daisysp::Compressor fx_;
    float set_[5] = {};  // The values its setters had last
};
