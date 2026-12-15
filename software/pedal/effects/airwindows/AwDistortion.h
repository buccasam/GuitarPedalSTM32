// Distortion: five clipping shapes, from soft to savage, in one box.
//
// Name: Distortion
// Groups: Drive
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows (Distortion)
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:
//   input     Input
//   mode      Mode: Density, Drive, Spiral, Mojo, Dyno
//   output    Output
//   drywet    Dry/Wet
//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class AwDistortion : public Effect {
public:
    explicit AwDistortion(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[344];  // The plugin itself, made by Init()
};
