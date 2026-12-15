// Looper: record a phrase, play over it, and add layers.
//
// Name: Looper
// Groups: Rhythm & Loop
// Source: DaisySeedProjects
// Upstream: https://github.com/bkshepherd/DaisySeedProjects (Software/GuitarPedal/Effect-Modules/looper_module.cpp)
// License: MIT (rewritten for this engine)
//
// Written anew after its controls. Leave mix at 1: your playing goes through. Holds 8 s, in 750 KB of RAM: nearly all
// the v3.x pedal has, so nothing else that needs much fits beside it.
//
// Parameters:
//   rec      off, on   On: records, or adds a layer. Off: plays it round. A footswitch suits it
//   speed    half, normal, double   The pitch goes with it
//   reverse  off, on
//   fade     0..1      How much older layers fade under each new one
//   level    0..1.5    The loop's
//   clear    off, on   On: throws the loop away
#pragma once

#include <cstdint>

#include "lib/Module.h"

class BkLooper : public Effect {
public:
    using Effect::Effect;

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    static constexpr size_t kMax = 384000;  // 8 s
    int16_t loop_[kMax] = {};
    size_t  length_ = 0;    // 0: nothing recorded yet
    size_t  recorded_ = 0;  // The first layer, while it is
    float   at_ = 0.0f, step_ = 1.0f, level_ = 1.0f, keep_ = 1.0f;
    bool    recording_ = false;
    float   layer_ = 0.0f;  // Fades a new layer in and out, so its ends don't click
};
