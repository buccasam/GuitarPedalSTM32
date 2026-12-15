// Dirt: a raw, gritty distortion with voicing controls.
//
// Name: Dirt
// Groups: Drive
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows (Dirt)
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:
//   gain      Gain
//   lowpass   Lowpass
//   highpass  Highpass
//   output    Output
//   drywet    Dry/Wet
//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class AwDirt : public Effect {
public:
    explicit AwDirt(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[696];  // The plugin itself, made by Init()
};
