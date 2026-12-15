// Tremo Square: a square tremolo that switches at zero crossings: no clicks.
//
// Name: Tremo Square
// Groups: Modulation, Rhythm & Loop
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows (TremoSquare)
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:
//   freq      Freq
//   drywet    Dry/Wet
//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class AwTremoSquare : public Effect {
public:
    explicit AwTremoSquare(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[64];  // The plugin itself, made by Init()
};
