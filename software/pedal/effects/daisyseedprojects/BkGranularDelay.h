// Granular Delay: replays what you just played as overlapping grains: pitched, scattered, or frozen into a pad.
//
// Name: Granular Delay
// Groups: Ambient, Delay, Pitch
// Source: DaisySeedProjects
// Upstream: https://github.com/bkshepherd/DaisySeedProjects (Software/GuitarPedal/Effect-Modules/granulardelay_module.cpp)
// License: MIT (rewritten for this engine)
//
// Written anew after its controls, with four grains where the original has two. Uses 512 KB of RAM.
//
// Parameters:
//   pitch     -24..24 semitones
//   size      20..500 ms   Short grains buzz, long ones blur
//   delay     0..1000 ms   How far back they start
//   spray     0..500 ms    And how far that strays, at random
//   feedback  0..0.9       Grains of grains: shimmer, with pitch
//   freeze    off, on      Stops listening: holds what it has
#pragma once

#include <cstdint>

#include "lib/Module.h"
#include "lib/dsp/DelayLine.h"

class BkGranularDelay : public Effect {
public:
    using Effect::Effect;

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    struct Grain {
        float phase;  // 0..1 through it
        float delay;  // Where it reads, in samples
    };
    static constexpr int kGrains = 4;
    float Random();

    DelayLine<131072> line_;  // 2.7 s
    Grain    grains_[kGrains] = {};
    float    sampleRate_ = 48000.0f;
    float    semitones_ = 1000.0f, ratio_ = 1.0f;
    float    size_ = 4800.0f, delay_ = 0.0f, spray_ = 0.0f, feedback_ = 0.0f;
    bool     frozen_ = false;
    uint32_t random_ = 1;
};
