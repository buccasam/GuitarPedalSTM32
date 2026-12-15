// Pitch Shifter: Clouds' two-grain shifter: up or down two octaves, chords too.
//
// Name: Pitch Shifter (Mutable)
// Groups: Pitch
// Source: Mutable Instruments
// Upstream: https://github.com/pichenettes/eurorack (clouds/dsp/fx/pitch_shifter.h)
// License: MIT
//
// Uses 9 KB of RAM.
//
// Parameters:
//   pitch  -24..24 semitones
//   size   0..1                Of its grains: tight and buzzy to smooth but late (40 ms)
#pragma once

#include "lib/Module.h"
#include "lib/Renew.h"

class MiPitchShifter : public Effect {
public:
    using Effect::Effect;

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    Storage<9 * 1024> state_;
    float pitch_ = 0.0f, ratio_ = 1.0f;
};
