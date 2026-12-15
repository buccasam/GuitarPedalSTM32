// NAM Lite: a neural network that plays a real amp or pedal, from a capture of it. The small model.
//
// Name: NAM Lite
// Groups: Amp & Cab, Drive
// Source: NAM
// Upstream: https://github.com/tone-3000/embedded
// Also built from: effects/nam/NamEngineLite.c
// License: MIT
//
// Made for 48 kHz, the pedal's rate. Uses 110 KB of RAM. Measured on the 280 MHz pedal: 79 % of its CPU, 97 % with the
// engine, so nothing else fits beside it; at 600 MHz it would be about 37 %.
//
// Parameters:
//   capture  Which capture: yours go in with tools/port/nam_captures.py
//   input    -24..24 dB   How hard it hits the amp: its gain
//   output   -24..24 dB
#pragma once

#include "lib/Module.h"
#include "lib/Renew.h"
#include "lib/dsp/DbGain.h"

class NamLite : public Effect {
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
    Storage<104 * 1024> state_;
#else
    Storage<164 * 1024> state_;  // The PC's engine keeps more, for its wider vectors
#endif
    int    capture_ = -1;
    int    settle_ = 0;  // Samples left to keep quiet, while the network fills with the new sound
    DbGain input_, output_;
    float  in_ = 1.0f, out_ = 1.0f;
};
