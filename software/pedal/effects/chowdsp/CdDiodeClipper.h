// Diode Clipper: the clipping stage of a distortion pedal, simulated part by part: a resistor, a capacitor and two diodes.
//
// Name: Diode Clipper
// Groups: Drive
// Source: ChowDSP
// Upstream: https://github.com/Chowdhury-DSP/chowdsp_wdf
// License: BSD-3-Clause
//
// Parameters:
//   drive  0..60 dB       Into the diodes
//   tone   200..20000 Hz  Where the capacitor rolls off the highs before they clip
//   diode  silicon, germanium, LED   Germanium clips early and soft, LEDs late and loud
//   level  -36..12 dB
#pragma once

#include "lib/Module.h"
#include "lib/Renew.h"
#include "lib/dsp/DbGain.h"

class CdDiodeClipper : public Effect {
public:
    using Effect::Effect;

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    Storage<256> circuit_;
    float  tone_ = 0.0f, diode_ = -1.0f;
    DbGain drive_, level_;
    float  in_ = 1.0f, out_ = 1.0f;
};
