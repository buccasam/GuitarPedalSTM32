// Tremolo: volume modulated by an LFO.
//
// Gain swings between 1 and (1 - depth). The LFO is DaisySP's Oscillator. All shapes pass through a
// ~2 ms smoother, so the square's edges don't click.
//
// Parameters:
//   rate   0.1..20 Hz
//   depth  0..1          0 = no effect, 1 = down to silence
//   shape  sine, triangle, square
//
// Free-running for now; syncing the rate to the tap tempo comes with the tempo-synced LFOs (roadmap step 7).
#pragma once

#include "Synthesis/oscillator.h"
#include "lib/Module.h"

class Tremolo : public Effect {
public:
    using Effect::Effect;

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    daisysp::Oscillator lfo_;
    float depth_ = 0.5f;
    float gain_ = 1.0f;          // Smoothed gain
    float smoothCoeff_ = 0.01f;  // One-pole smoother, ~2 ms
};
