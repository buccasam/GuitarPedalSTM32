// Pop 2: an over-the-top compressor that makes notes pop.
//
// Name: Pop 2
// Groups: Dynamics
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows (Pop2)
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:
//   compres   Compres
//   attack    Attack
//   release   Release
//   drive     Drive
//   drywet    Dry/Wet
//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class AwPop2 : public Effect {
public:
    explicit AwPop2(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[464];  // The plugin itself, made by Init()
};
