// Vari Mu: a tube-style compressor that squeezes harder as it gets louder.
//
// Name: Vari Mu
// Groups: Dynamics
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows (VariMu)
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:
//   intensty  Intensty
//   speed     Speed
//   output    Output
//   drywet    Dry/Wet
//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class AwVariMu : public Effect {
public:
    explicit AwVariMu(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[192];  // The plugin itself, made by Init()
};
