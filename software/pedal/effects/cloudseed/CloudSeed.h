// CloudSeed: huge, evolving reverbs: up to twelve modulated delay lines, each with its own diffusers.
//
// Name: CloudSeed
// Groups: Reverb, Ambient
// Source: CloudSeed
// Upstream: https://github.com/GhostNoteAudio/CloudSeedCore
// License: MIT
//
// Uses about 60 MB of RAM: for the virtual pedal and the Samples screen, not for any chip.
//
// Parameters:
//   time       0..1     Decay: 0.05 to 60 s
//   size       0..1     The delay lines: 20 to 1000 ms
//   predelay   0..1     0 to 500 ms
//   lines      1..12    Delay lines: fewer is sparser, and cheaper
//   diffusion  0..1     Grainy to smooth
//   early      off, on  Smear the sound before the delay lines too
//   mod        0..1     How far the delays drift: a chorus in the tail
//   rate       0..1     How fast
//   lowcut     0..1     20 to 1000 Hz
//   highcut    0..1     400 to 20000 Hz
//   level      0..1     -30 to 0 dB
#pragma once

#include "lib/Module.h"
#include "lib/Renew.h"

class CloudSeed : public Effect {
public:
    using Effect::Effect;

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    // Its delay lines have room for two seconds at 192 kHz, each
    Storage<64 * 1024 * 1024> state_;
    bool  made_ = false;
    float set_[11] = {};  // The values the engine had last
};
