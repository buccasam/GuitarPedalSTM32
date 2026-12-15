// Logical 4: a classic bus compressor.
//
// Name: Logical 4
// Groups: Dynamics
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows (Logical4)
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:
//   threshold Threshold
//   ratio     Ratio
//   speed     Speed
//   makeupgn  MakeupGn
//   drywet    Dry/Wet
//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class AwLogical4 : public Effect {
public:
    explicit AwLogical4(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[48600];  // The plugin itself, made by Init()
};
