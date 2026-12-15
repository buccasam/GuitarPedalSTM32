// Tube 2: tube warmth: gentle, asymmetric saturation.
//
// Name: Tube 2
// Groups: Drive, Tape & Lo-Fi
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows (Tube2)
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:
//   input     Input
//   tube      Tube
//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class AwTube2 : public Effect {
public:
    explicit AwTube2(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[96];  // The plugin itself, made by Init()
};
