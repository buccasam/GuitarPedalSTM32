// Star Child 2: a strange, digital echo-reverb from early hardware.
//
// Name: Star Child 2
// Groups: Ambient, Delay, Reverb
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows (StarChild2)
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:
//   sustain   Sustain
//   grain     Grain
//   drywet    Dry/Wet
//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class AwStarChild2 : public Effect {
public:
    explicit AwStarChild2(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[365400];  // The plugin itself, made by Init()
};
