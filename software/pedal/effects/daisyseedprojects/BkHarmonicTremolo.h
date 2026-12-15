// Harmonic Tremolo: lows and highs fade in turn, like the brown-panel Fender amps: more of a swirl than a chop.
//
// Name: Harmonic Tremolo
// Groups: Modulation
// Source: DaisySeedProjects
// Upstream: https://github.com/bkshepherd/DaisySeedProjects (Software/GuitarPedal/Effect-Modules/harmonic_tremolo_module.cpp)
// License: MIT (rewritten for this engine)
//
// Parameters:
//   rate   0.2..16 Hz        Speed when sync is off
//   sync   off, 4/1 .. 1/16  One swing per note length at the tap tempo
//   depth  0..1
#pragma once

#include "lib/Module.h"
#include "lib/dsp/Biquad.h"
#include "lib/tempo/BeatSync.h"

class BkHarmonicTremolo : public Effect {
public:
    using Effect::Effect;

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    BeatSync sync_;
    Biquad   eq_[5];  // The amp's voice
    float    sampleRate_ = 48000.0f;
    float    phase_ = 0.0f, inc_ = 0.0f;
    float    depth_ = 0.0f, depthTarget_ = 0.0f;
    float    low_ = 0.0f, high_ = 0.0f;  // The crossover filters' states
    float    lowCoeff_ = 0.02f, highCoeff_ = 0.08f;
};
