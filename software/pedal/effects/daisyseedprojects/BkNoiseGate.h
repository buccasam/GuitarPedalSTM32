// Noise Gate: silence between notes: shuts when the playing drops below a level.
//
// Name: Noise Gate
// Groups: Dynamics
// Source: DaisySeedProjects
// Upstream: https://github.com/bkshepherd/DaisySeedProjects (Software/GuitarPedal/Effect-Modules/noise_gate_module.cpp)
// License: MIT (rewritten for this engine)
//
// Parameters:
//   threshold  -80..-20 dB   Quieter than this is shut out
//   attack     0.1..20 ms    How fast it hears a note
//   hold       0..500 ms     Stays open this long after
//   fade       5..1000 ms    Then fades out over this
#pragma once

#include "lib/Module.h"
#include "lib/dsp/DbGain.h"

class BkNoiseGate : public Effect {
public:
    using Effect::Effect;

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    DbGain threshold_;
    float  sampleRate_ = 48000.0f;
    float  open_ = 0.0f, attack_ = 0.1f, attackMs_ = 0.0f, release_ = 0.001f, hold_ = 0.0f, fade_ = 0.0f;
    float  env_ = 0.0f, gain_ = 0.0f, held_ = 0.0f;  // held_: samples left before it starts to shut
};
