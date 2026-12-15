// Hard Vacuum: tube-like distortion in stages, with warmth and aura controls.
//
// Name: Hard Vacuum
// Groups: Drive
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows (HardVacuum)
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:
//   drive     Drive
//   warmth    Warmth
//   aura      Aura
//   output    Output
//   drywet    Dry/Wet
//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class AwHardVacuum : public Effect {
public:
    explicit AwHardVacuum(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[80];  // The plugin itself, made by Init()
};
