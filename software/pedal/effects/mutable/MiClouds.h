// Clouds: the granular processor: records the guitar all the time and plays it back as clouds of grains, stretched, looped or smeared.
//
// Name: Clouds (Mutable)
// Groups: Ambient, Pitch, Delay
// Source: Mutable Instruments
// Upstream: https://github.com/pichenettes/eurorack (clouds/dsp/granular_processor.cc)
// License: MIT
//
// The module runs at 32 kHz and 16 bits; this is its code at the pedal's 48 kHz, so its times are two thirds as long.
// Spectral mode works out a whole 4096-point FFT in one go, every 1024 samples: on a chip that will need spreading out.
// Uses 208 KB of RAM.
//
// Parameters:
//   mode      grains, stretch, loop, spectral
//   position  0..1        Where in the recording it plays: now, to about a second and a half ago
//   size      0..1        Of each grain, or the loop
//   pitch     -24..24 semitones
//   density   0..1        Grains: none at 0.5, evenly spaced below, at random above. Loop, stretch: smear
//   texture   0..1        Grains: their shape, then smear. Loop, stretch: dark to thin. Spectral: coarser
//   feedback  0..1        What it plays, recorded again
//   reverb    0..1
//   freeze    off, on     Stop recording: hold what is there
#pragma once

#include "lib/Module.h"
#include "lib/Renew.h"

class MiClouds : public Effect {
public:
    using Effect::Effect;

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    Storage<208 * 1024> state_;
};
