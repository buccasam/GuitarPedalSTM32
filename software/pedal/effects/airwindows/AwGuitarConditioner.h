// Guitar Conditioner: tightens and brightens a guitar ahead of a distortion.
//
// Name: Guitar Conditioner
// Groups: EQ & Filters, Drive
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows (GuitarConditioner)
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:

//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class AwGuitarConditioner : public Effect {
public:
    explicit AwGuitarConditioner(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[136];  // The plugin itself, made by Init()
};
