// Bright Ambience 3: a bright wash of prime-number echoes.
//
// Name: Bright Ambience 3
// Groups: Reverb, Ambient
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows (BrightAmbience3)
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:
//   start     Start
//   length    Length
//   feedback  Feedback
//   drywet    Dry/Wet
//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class AwBrightAmbience3 : public Effect {
public:
    explicit AwBrightAmbience3(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[524672];  // The plugin itself, made by Init()
};
