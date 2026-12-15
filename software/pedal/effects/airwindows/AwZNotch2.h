// Z Notch 2: a sampler's gritty analogue notch.
//
// Name: Z Notch 2
// Groups: EQ & Filters
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows (ZNotch2)
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:
//   input     Input
//   freq      Freq
//   output    Output
//   poles     Poles
//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class AwZNotch2 : public Effect {
public:
    explicit AwZNotch2(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[968];  // The plugin itself, made by Init()
};
