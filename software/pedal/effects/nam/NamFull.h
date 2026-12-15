// NAM Full: a neural network that plays a real amp or pedal, from a capture of it. The full-size model.
//
// Name: NAM Full
// Groups: Amp & Cab, Drive
// Source: NAM
// Upstream: https://github.com/tone-3000/embedded
// Also built from: effects/nam/NamEngineFull.c
// License: MIT
//
// Made for 48 kHz, the pedal's rate. Uses 300 KB of RAM. Measured on the 280 MHz pedal: 349 % of its CPU, so at 600 MHz it
// would still be about 160 %: for the virtual pedal.
//
// Parameters:
//   capture  Which capture: yours go in with tools/port/nam_captures.py
//   input    -24..24 dB   How hard it hits the amp: its gain
//   output   -24..24 dB
#pragma once

#include "lib/Module.h"
#include "lib/Renew.h"
#include "lib/dsp/DbGain.h"

class NamFull : public Effect {
public:
    using Effect::Effect;

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    void Load(int capture);

#if defined(__ARM_ARCH_7EM__)
    Storage<312 * 1024> state_;
#else
    Storage<463 * 1024> state_;  // The PC's engine keeps more, for its wider vectors
#endif
    int    capture_ = -1;
    int    settle_ = 0;  // Samples left to keep quiet, while the network fills with the new sound
    DbGain input_, output_;
    float  in_ = 1.0f, out_ = 1.0f;
};
