// Plate A: a classic plate, the A of four.
//
// Name: Plate A
// Groups: Reverb
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows (kPlateA)
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:
//   inputpad  InputPad
//   damping   Damping
//   lowcut    Low Cut
//   predelay  Predelay
//   wetness   Wetness
//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class AwKPlateA : public Effect {
public:
    explicit AwKPlateA(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[586320];  // The plugin itself, made by Init()
};
