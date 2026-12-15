// Oscillator: a signal source, e.g. the carrier for ring modulation (Multiply in lib/dsp/Blocks.h).
//
// Name: Oscillator
// Groups: Sources
//
// Wraps DaisySP's Oscillator. Triangle, square and saw are band-limited (PolyBLEP), so they don't alias
// at audio rates.
//
// Parameters:
//   freq   0.1..5000 Hz
//   shape  sine, triangle, square, saw
//   level  0..1
#pragma once

#include "Synthesis/oscillator.h"
#include "lib/Module.h"

class Oscillator : public Source {
public:
    using Source::Source;

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;
    void Process(float *out, size_t frames) override;

private:
    daisysp::Oscillator osc_;
    float levelTarget_ = 1.0f;
    float level_ = 1.0f;
    bool  primed_ = false;  // First Update jumps straight to the target level
};
