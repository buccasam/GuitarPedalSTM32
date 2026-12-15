// Pitch Shifter: moves everything up in semitones, chords included, with a grainy warble.
//
// Name: Pitch Shifter
// Groups: Pitch
// Source: DaisySP
// Upstream: https://github.com/electro-smith/DaisySP (Source/Effects/pitchshifter.h)
// License: MIT
//
// Up only: DaisySP works out downward shifts with the upward ratio, so they come out of tune (an octave down stops
// the sound). For lower, use the Mutable Instruments one or Poly Octave. Uses 131 KB of RAM.
//
// Parameters:
//   pitch  0..23 semitones   Up only
//   size   20..340 ms        The pieces it works in: short is tight and buzzy, long is smooth but late
//   fun    0..1              Random wobble, like a worn tape
#pragma once

#include "Effects/pitchshifter.h"
#include "lib/Module.h"

class DsPitchShifter : public Effect {
public:
    using Effect::Effect;

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    daisysp::PitchShifter fx_;
    float sampleRate_ = 48000.0f;
    float size_ = 0.0f;  // Samples; setting it works out the pitch again
};
