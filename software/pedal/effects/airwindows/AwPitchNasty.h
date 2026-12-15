// Pitch Nasty: a crude, dirty pitch shifter.
//
// Name: Pitch Nasty
// Groups: Pitch, Tape & Lo-Fi
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows (PitchNasty)
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:
//   note      Note
//   bend      Bend
//   grind     Grind
//   feedbck   Feedbck
//   output    Output
//   drywet    Dry/Wet
//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class AwPitchNasty : public Effect {
public:
    explicit AwPitchNasty(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[160152];  // The plugin itself, made by Init()
};
