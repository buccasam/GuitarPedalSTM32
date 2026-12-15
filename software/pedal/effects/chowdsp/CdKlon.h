// Centaur: the Klon Centaur overdrive, simulated from its circuit: the clean sound and the clipped one run side by side.
//
// Name: Centaur
// Groups: Drive
// Source: ChowDSP
// Upstream: https://github.com/jatinchowdhury18/KlonCentaur (TeensyCentaur)
// License: BSD-3-Clause
//
// Parameters:
//   gain    0..1         Brings in the clipping as it takes out the clean low end
//   treble  0..1
//   level   -24..24 dB
#pragma once

#include "lib/Module.h"
#include "lib/Renew.h"
#include "lib/dsp/DbGain.h"

class CdKlon : public Effect {
public:
    using Effect::Effect;

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    Storage<3200> circuit_;
    float  sampleRate_ = 48000.0f;
    float  gain_ = -1.0f, treble_ = -1.0f;
    DbGain level_;
    float  out_ = 1.0f;
};
