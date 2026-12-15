// Compressor: evens out loud and quiet, with a soft knee: it eases in around the threshold.
//
// Name: Compressor
// Groups: Dynamics
// Source: Q
// Upstream: https://github.com/cycfi/q (q_lib/include/q/fx/dynamic.hpp)
// License: MIT (rewritten for this engine)
//
// Parameters:
//   threshold  -60..0 dB
//   ratio      1..20 : 1
//   knee       0..24 dB       How gradually it comes in
//   attack     0.1..100 ms
//   release    10..1000 ms
//   makeup     0..30 dB       Louder after it
#pragma once

#include "lib/Module.h"

class QCompressor : public Effect {
public:
    using Effect::Effect;

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    float sampleRate_ = 48000.0f;
    float threshold_ = 0.0f, lower_ = 0.0f, upper_ = 0.0f, knee_ = 0.0f;  // dB
    float slope_ = 0.0f, makeup_ = 0.0f;
    float attackMs_ = 0.0f, releaseMs_ = 0.0f, attack_ = 0.1f, release_ = 0.001f;
    float env_ = 0.0f;
};
