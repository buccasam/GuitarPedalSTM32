// Gain: clean gain or attenuation, nothing else. For levelling a branch, a boost, or a volume control.
//
// Name: Gain
// Groups: Dynamics
//
// Parameters:
//   gain  -60..+24 dB   0 dB passes the signal unchanged; -60 dB is silence
//
// Changes ramp across one block, so moving it doesn't click. No clipping of its own: a boost into the
// output can clip there.
#pragma once

#include "lib/Module.h"
#include "lib/dsp/DbGain.h"

class Gain : public Effect {
public:
    using Effect::Effect;

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    float target_ = 1.0f;  // Linear gain wanted
    DbGain db_{-60.0f};   // -60 dB: off
    float gain_ = 1.0f;    // At the end of the last block
    bool  primed_ = false; // The first Update jumps straight to the target
};
