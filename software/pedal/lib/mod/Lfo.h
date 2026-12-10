// A low-frequency oscillator: a mod matrix source (lfoA..lfoD) that sweeps parameters.
//
// Parameters (as lfoA.rate, lfoA.sync, lfoA.shape):
//   rate   0.02..20 Hz   used when sync is off
//   sync   off, or one cycle per note length at the tap tempo (4/1 = four bars of 4/4 ... 1/16). Synced
//          LFOs are locked to the beat: tapping the tempo realigns them
//   shape  sine, triangle, square, saw-up, saw-down, random (a new level each cycle)
//
// Output -1..1, read with Value() once per block. Route it with `range` to sweep a parameter between two
// values ("route lfoA lpf.freq range 300 3000"), or with `offset` to wobble around the parameter's value.
// No hardware access.
#pragma once

#include <cstdint>

#include "lib/Module.h"

class Lfo : public Module {
public:
    using Module::Module;

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;  // Advances by one block

    float Value() const { return value_; }

private:
    float Shape(float phase);

    float    phase_ = 0.0f;      // 0..1 within the cycle
    float    beats_ = 0.0f;      // Whole beats counted since start, for synced cycles longer than a beat
    float    lastBeatPhase_ = 0.0f;
    float    value_ = 0.0f;
    float    random_ = 0.0f;     // Level held by the random shape
    uint32_t seed_ = 22222u;
    int      shape_ = 0;
};
