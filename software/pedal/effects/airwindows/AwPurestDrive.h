// Purest Drive: a very clean saturation that only works on the peaks.
//
// Name: Purest Drive
// Groups: Drive
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows (PurestDrive)
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:
//   drive     Drive
//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class AwPurestDrive : public Effect {
public:
    explicit AwPurestDrive(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[80];  // The plugin itself, made by Init()
};
