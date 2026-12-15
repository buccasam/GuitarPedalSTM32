// Glitch Shifter: a pitch shifter that glitches on purpose.
//
// Name: Glitch Shifter
// Groups: Pitch
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows (GlitchShifter)
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:
//   note      Note
//   trim      Trim
//   tighten   Tighten
//   feedbck   Feedbck
//   drywet    Dry/Wet
//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class AwGlitchShifter : public Effect {
public:
    explicit AwGlitchShifter(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[1059152];  // The plugin itself, made by Init()
};
