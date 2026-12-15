// Gatelope: a gate that closes as a filter, highs and lows at their own speeds.
//
// Name: Gatelope
// Groups: Dynamics
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows (Gatelope)
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:
//   thresh    Thresh
//   trebsus   TrebSus
//   basssus   BassSus
//   attacks   AttackS
//   drywet    Dry/Wet
//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class AwGatelope : public Effect {
public:
    explicit AwGatelope(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[144];  // The plugin itself, made by Init()
};
