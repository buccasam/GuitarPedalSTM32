// Soft Gate: a noise gate that fades to dark instead of switching.
//
// Name: Soft Gate
// Groups: Dynamics
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows (SoftGate)
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:
//   thresh    Thresh
//   darken    Darken
//   silence   Silence
//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class AwSoftGate : public Effect {
public:
    explicit AwSoftGate(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[112];  // The plugin itself, made by Init()
};
