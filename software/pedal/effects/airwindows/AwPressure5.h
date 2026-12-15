// Pressure 5: a punchy compressor with a clipper after it.
//
// Name: Pressure 5
// Groups: Dynamics
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows (Pressure5)
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:
//   pressre   Pressre
//   speed     Speed
//   mewines   Mewines
//   pawclaw   PawClaw
//   output    Output
//   drywet    Dry/Wet
//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class AwPressure5 : public Effect {
public:
    explicit AwPressure5(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[632];  // The plugin itself, made by Init()
};
