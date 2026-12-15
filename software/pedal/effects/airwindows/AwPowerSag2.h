// Power Sag 2: a power supply's sag: the sound collapses under load.
//
// Name: Power Sag 2
// Groups: Amp & Cab, Dynamics
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows (PowerSag2)
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:
//   range     Range
//   invwet    Inv/Wet
//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class AwPowerSag2 : public Effect {
public:
    explicit AwPowerSag2(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[262248];  // The plugin itself, made by Init()
};
