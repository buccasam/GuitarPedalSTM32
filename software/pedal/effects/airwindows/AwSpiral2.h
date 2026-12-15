// Spiral 2: smooth sine-based saturation with a highpass and presence.
//
// Name: Spiral 2
// Groups: Drive
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows (Spiral2)
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:
//   input     Input
//   highpass  Highpass
//   presence  Presence
//   output    Output
//   drywet    Dry/Wet
//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class AwSpiral2 : public Effect {
public:
    explicit AwSpiral2(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[112];  // The plugin itself, made by Init()
};
