// Air 3: adds an airy top end.
//
// Name: Air 3
// Groups: EQ & Filters
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows (Air3)
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:
//   air       Air
//   gnd       Gnd
//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class AwAir3 : public Effect {
public:
    explicit AwAir3(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[304];  // The plugin itself, made by Init()
};
