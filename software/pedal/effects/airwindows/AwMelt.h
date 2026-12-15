// Melt: a smear of delays that melts the sound.
//
// Name: Melt
// Groups: Delay, Ambient
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows (Melt)
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:
//   depth     Depth
//   range     Range
//   output    Output
//   drywet    Dry/Wet
//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class AwMelt : public Effect {
public:
    explicit AwMelt(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[256608];  // The plugin itself, made by Init()
};
