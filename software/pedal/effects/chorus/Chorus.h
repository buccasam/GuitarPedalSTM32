// Chorus: the guitar plus copies of it, each delayed by a slowly swaying amount, so they drift in time and pitch against it.
//
// Name: Chorus
// Groups: Modulation
//
// Each copy (voice) reads a delay line at delay + swing * sin(LFO), the voices spread evenly around the LFO's
// cycle, so while one sharpens another flattens. The output is half dry, half the voices: the classic
// chorus blend. `mix` (every effect's) fades that towards the dry guitar.
//
// Parameters:
//   rate    0.05..5 Hz   How fast the voices sway. Slow (0.3-1 Hz) is lush, fast is wobbly
//   sync    off, 4/1..1/16  One cycle per note length at the tap tempo, locked to the beat, like the LFOs
//                        and Tremolo. Overrides rate
//   depth   0..1         How far: at 1 each voice's delay swings by +-5 ms (less for short delays)
//   delay   5..30 ms     The voices' average delay. Short: tight and bright; long: wide, almost a doubling
//   voices  1..3         More voices: thicker and smoother
//
// Delay and swing changes glide over ~50 ms, so turning a knob bends the pitch instead of clicking.
// Uses 16 KB of RAM (up to 96 kHz); the cost is small (a few interpolated reads per sample).
#pragma once

#include "lib/Module.h"
#include "lib/dsp/DelayLine.h"
#include "lib/tempo/BeatSync.h"

class Chorus : public Effect {
public:
    using Effect::Effect;

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    DelayLine<4096> line_;
    float sampleRate_ = 48000.0f;
    float phase_ = 0.0f;       // LFO, 0..1
    float phaseInc_ = 0.0f;
    BeatSync sync_;
    int   voices_ = 2;
    float delay_ = 0.0f, delayTarget_ = 0.0f;  // Samples
    float swing_ = 0.0f, swingTarget_ = 0.0f;  // Samples
    float glide_ = 0.0f;       // One-pole coefficient, ~50 ms
};
