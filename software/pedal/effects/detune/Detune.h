// Detune: the guitar plus copies shifted a few cents up and down, slightly delayed: the thick "micro-pitch" doubling.
//
// Name: Detune
// Groups: Modulation, Pitch
//
// Each copy is a pitch shifter made of a delay line read at a steadily changing delay (a delay that shrinks
// plays faster, so higher). The delay can't change forever, so two read heads take turns, half a window
// apart, each faded in and out so the two always sum to one: the head that jumps back is silent when
// it jumps, and most of the time one head plays alone. The output is half dry, half the copies. Unlike a
// chorus, the shift doesn't sway: it's a constant few cents, so it sounds like a second player rather than
// a wobble.
//
// Parameters:
//   cents   0..50       How far each copy is shifted. 5-15 is a subtle doubling, 25+ goes out of tune
//   delay   0..50 ms    Extra delay of the copies: a short slap makes them sound more like a second take
//   voices  up / up+down  One copy shifted up, or one up and one down (wider, and the pitch stays centred)
//   window  20..80 ms   The heads' window. Shorter: tighter in time but a faint flutter; longer: smoother but smears attacks
//
// Delay changes glide over ~50 ms. Uses 64 KB of RAM (up to 96 kHz).
#pragma once

#include "lib/Module.h"
#include "lib/dsp/DelayLine.h"

class Detune : public Effect {
public:
    using Effect::Effect;

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    DelayLine<16384> line_;
    float sampleRate_ = 48000.0f;
    float phase_[2] = {0.0f, 0.0f};  // Each copy's position in its window, 0..1
    float inc_[2] = {0.0f, 0.0f};    // Per sample: (1 - pitch ratio) / window
    int   voices_ = 2;
    float window_ = 0.0f;            // Samples
    float delay_ = 0.0f, delayTarget_ = 0.0f;  // Samples
    float glide_ = 0.0f;
};
