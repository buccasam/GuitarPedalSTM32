// Distortion: five clippers in one, from hard through tube to fuzz, with a tilt tone control.
//
// Name: Distortion
// Groups: Drive
// Source: DaisySeedProjects
// Upstream: https://github.com/bkshepherd/DaisySeedProjects (Software/GuitarPedal/Effect-Modules/distortion_module.cpp)
// License: MIT (rewritten for this engine)
//
// Without the original's oversampling, and without its sixth type (diode), which there does the same as hard.
//
// Parameters:
//   type       hard, soft, fuzz, tube, stages   stages: three clippers one after another
//   gain       1..30        Into the clipper
//   intensity  0..1         How hard it clips (hard: how low)
//   tone       0..1         Dark to bright
//   level      -36..6 dB
#pragma once

#include "lib/Module.h"
#include "lib/dsp/Biquad.h"
#include "lib/dsp/DbGain.h"

class BkDistortion : public Effect {
public:
    using Effect::Effect;

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    Biquad post_;
    DbGain level_;
    int    type_ = 0;
    float  in_ = 1.0f, drive_ = 1.0f, out_ = 1.0f;
    float  tone_ = -1.0f, toneCoeff_ = 0.1f, low_ = 0.0f;
    float  pre_ = 0.0f, preCoeff_ = 0.02f;  // High-pass ahead of the clipper, so lows don't turn to mud
    float  dc_ = 0.0f;
    float  sampleRate_ = 48000.0f;
};
