// Swell: removes the pick: every note swells in.
//
// Name: Swell
// Groups: Dynamics, Ambient
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows (Swell)
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:
//   thresh    Thresh
//   swell     Swell
//   drywet    Dry/Wet
//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class AwSwell : public Effect {
public:
    explicit AwSwell(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[72];  // The plugin itself, made by Init()
};
