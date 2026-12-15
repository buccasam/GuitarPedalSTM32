// Dust Bunny: a lint-clogged, broken digital distortion.
//
// Name: Dust Bunny
// Groups: Tape & Lo-Fi
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows (DustBunny)
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:
//   bunny     Bunny
//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class AwDustBunny : public Effect {
public:
    explicit AwDustBunny(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[156];  // The plugin itself, made by Init()
};
