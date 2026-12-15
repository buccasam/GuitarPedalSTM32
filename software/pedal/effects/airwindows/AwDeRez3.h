// De Rez 3: sample rate and bit depth reduction that glides smoothly.
//
// Name: De Rez 3
// Groups: Tape & Lo-Fi
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows (DeRez3)
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:
//   rate      Rate
//   rez       Rez
//   drywet    Dry/Wet
//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class AwDeRez3 : public Effect {
public:
    explicit AwDeRez3(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[208];  // The plugin itself, made by Init()
};
