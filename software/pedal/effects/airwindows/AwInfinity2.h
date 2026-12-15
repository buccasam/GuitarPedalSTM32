// Infinity 2: a reverb that can sustain for ever.
//
// Name: Infinity 2
// Groups: Reverb, Ambient
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows (Infinity2)
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:
//   filter    Filter
//   size      Size
//   damping   Damping
//   allpass   Allpass
//   feedback  Feedback
//   drywet    Dry/Wet
//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class AwInfinity2 : public Effect {
public:
    explicit AwInfinity2(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[1150048];  // The plugin itself, made by Init()
};
