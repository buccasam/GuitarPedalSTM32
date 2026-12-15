// Multi-tap Delay: one delay heard at three points, for rhythms a plain echo can't make.
//
// Name: Multi-tap Delay
// Groups: Delay, Rhythm & Loop
// Source: DaisySeedProjects
// Upstream: https://github.com/bkshepherd/DaisySeedProjects (Software/GuitarPedal/Effect-Modules/multi_delay_module.cpp)
// License: MIT (rewritten for this engine)
//
// Without the original's pitch shifters. Set mix to 0.5 or less: at 1 only the repeats sound. Uses 512 KB of RAM.
//
// Parameters:
//   time      20..1300 ms   The delay that repeats
//   feedback  0..0.95
//   tap2      0.1..2 x      The second tap, against the time
//   tap3      0.1..2 x      The third
//   level1    0..1
//   level2    0..1
//   level3    0..1
#pragma once

#include "lib/Module.h"
#include "lib/dsp/DelayLine.h"

class BkMultiTap : public Effect {
public:
    using Effect::Effect;

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    static constexpr int kTaps = 3;
    DelayLine<131072> line_;  // 2.7 s
    float sampleRate_ = 48000.0f;
    float at_[kTaps] = {}, target_[kTaps] = {}, level_[kTaps] = {};  // Samples
    float feedback_ = 0.0f;
};
