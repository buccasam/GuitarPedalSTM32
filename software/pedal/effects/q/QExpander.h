// Expander: a compressor the other way round: makes quiet things quieter. A gentler noise gate.
//
// Name: Expander
// Groups: Dynamics
// Source: Q
// Upstream: https://github.com/cycfi/q (q_lib/include/q/fx/dynamic.hpp)
// License: MIT (rewritten for this engine)
//
// Parameters:
//   threshold  -80..-10 dB   Quieter than this gets quieter still
//   ratio      1..10         By how many times
//   attack     0.1..50 ms
//   release    10..1000 ms
//   range      0..80 dB      But never by more than this
#pragma once

#include "lib/Module.h"

class QExpander : public Effect {
public:
    using Effect::Effect;

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    float sampleRate_ = 48000.0f;
    float threshold_ = 0.0f, slope_ = 0.0f, range_ = 0.0f;
    float attackMs_ = 0.0f, releaseMs_ = 0.0f, attack_ = 0.1f, release_ = 0.001f;
    float env_ = 0.0f;
};
