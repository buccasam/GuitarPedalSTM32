// Flanger: the guitar plus a copy delayed by a few sweeping milliseconds, fed back: the jet-plane whoosh.
//
// Name: Flanger
// Groups: Modulation
//
// Adding a copy delayed by d cuts notches into the spectrum (at odd multiples of 1/(2d)); sweeping d moves
// them up and down. Feedback sharpens the notches into resonant peaks; negative feedback puts the peaks
// where the notches were, for a hollower sound. The output is half dry, half the delayed copy.
//
// Parameters:
//   rate      0.02..5 Hz     How fast the sweep goes
//   sync      off, 4/1..1/16  One cycle per note length at the tap tempo, locked to the beat (the top of
//                            the sweep on the beat), like the LFOs and Tremolo. Overrides rate
//   depth     0..1           How much of the range it covers: 1 sweeps from 0.1 ms up to `delay`
//   delay     0.5..10 ms     The longest delay of the sweep: lower = higher, brighter whoosh
//   feedback  -0.95..0.95    Resonance (regen). Near +-0.95 it rings like a metal tube
//   shape     triangle/sine  The sweep's shape. Triangle is the classic even sweep
//
// Delay changes glide over ~50 ms. The feedback path is softly limited, so it can't run away on loud
// input. Uses 4 KB of RAM (up to 96 kHz).
#pragma once

#include "lib/Module.h"
#include "lib/dsp/DelayLine.h"
#include "lib/tempo/BeatSync.h"

class Flanger : public Effect {
public:
    using Effect::Effect;

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    DelayLine<1024> line_;
    float sampleRate_ = 48000.0f;
    float phase_ = 0.0f;  // LFO, 0..1
    float phaseInc_ = 0.0f;
    BeatSync sync_;
    bool  sine_ = false;
    float feedback_ = 0.0f;
    float outGain_ = 1.0f;  // Keeps the resonant peaks near the dry level
    float top_ = 0.0f, topTarget_ = 0.0f;        // Longest delay, samples
    float bottom_ = 0.0f, bottomTarget_ = 0.0f;  // Shortest delay, samples
    float glide_ = 0.0f;
};
