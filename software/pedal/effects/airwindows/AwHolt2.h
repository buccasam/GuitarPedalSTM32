// Holt 2: a resonant lowpass with a huge low end.
//
// Name: Holt 2
// Groups: EQ & Filters
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows (Holt2)
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:
//   freq      Freq
//   reso      Reso
//   poles     Poles
//   output    Output
//   drywet    Dry/Wet
//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class AwHolt2 : public Effect {
public:
    explicit AwHolt2(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[320];  // The plugin itself, made by Init()
};
