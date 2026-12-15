// Butter Comp 2: a very soft, rich compressor.
//
// Name: Butter Comp 2
// Groups: Dynamics
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows (ButterComp2)
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:
//   compress  Compress
//   output    Output
//   drywet    Dry/Wet
//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class AwButterComp2 : public Effect {
public:
    explicit AwButterComp2(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[168];  // The plugin itself, made by Init()
};
