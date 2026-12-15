// Fracture 2: a wave-folding distortion that breaks up instead of flattening.
//
// Name: Fracture 2
// Groups: Drive
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows (Fracture2)
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:
//   drive     Drive
//   fractre   Fractre
//   thresh    Thresh
//   output    Output
//   drywet    Dry/Wet
//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class AwFracture2 : public Effect {
public:
    explicit AwFracture2(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[128];  // The plugin itself, made by Init()
};
