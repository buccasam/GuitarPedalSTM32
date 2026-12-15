// Cabinet: the sound of a guitar speaker in its box, with a microphone on it. Put it after an amp or a distortion.
//
// Name: Cabinet
// Groups: Amp & Cab
// Source: DaisySeedProjects
// Upstream: https://github.com/bkshepherd/DaisySeedProjects (Software/GuitarPedal/Effect-Modules/ir_module.cpp)
// License: MIT (rewritten for this engine)
//
// Parameters:
//   cab     rhythm, lead   Which one
//   length  5..21 ms       How much of it: shorter costs less CPU, and loses some lows
//   level   -24..12 dB
#pragma once

#include "lib/Module.h"
#include "lib/dsp/DbGain.h"

class BkCabinet : public Effect {
public:
    using Effect::Effect;

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    static constexpr size_t kTaps = 1024;
    DbGain level_;
    float  history_[kTaps + 4 + kMaxBlockFrames] = {};  // Oldest first
    int    cab_ = 0;
    size_t taps_ = kTaps;
    float  gain_ = 1.0f;
};
