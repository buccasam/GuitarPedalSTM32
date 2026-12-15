// Ensemble: a string-machine ensemble of many voices.
//
// Name: Ensemble
// Groups: Modulation
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows (Ensemble)
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:
//   ensemble  Ensemble
//   fullness  Fullness
//   brighten  Brighten
//   drywet    Dry/Wet
//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class AwEnsemble : public Effect {
public:
    explicit AwEnsemble(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[524848];  // The plugin itself, made by Init()
};
