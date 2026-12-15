// Graphic EQ: six bands an octave apart, where a guitar lives.
//
// Name: Graphic EQ
// Groups: EQ & Filters
// Source: DaisySeedProjects
// Upstream: https://github.com/bkshepherd/DaisySeedProjects (Software/GuitarPedal/Effect-Modules/geq_module.cpp)
// License: MIT (rewritten for this engine)
//
// Parameters:
//   b100   -15..15 dB   At 100 Hz
//   b200   -15..15 dB   At 200 Hz
//   b400   -15..15 dB   At 400 Hz
//   b800   -15..15 dB   At 800 Hz
//   b1600  -15..15 dB   At 1600 Hz
//   b3200  -15..15 dB   At 3200 Hz
#pragma once

#include "lib/Module.h"
#include "lib/dsp/Biquad.h"

class BkGraphicEq : public Effect {
public:
    using Effect::Effect;

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    static constexpr int kBands = 6;
    Biquad band_[kBands];
    float  gain_[kBands] = {};  // What the bands are set to
    float  sampleRate_ = 48000.0f;
};
