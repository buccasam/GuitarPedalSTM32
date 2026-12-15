// Density 2: smooth analogue-style saturation that thickens, or thins out when turned down.
//
// Name: Density 2
// Groups: Drive
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows (Density2)
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:
//   density   Density
//   highpass  Highpass
//   output    Output
//   drywet    Dry/Wet
//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class AwDensity2 : public Effect {
public:
    explicit AwDensity2(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[200];  // The plugin itself, made by Init()
};
