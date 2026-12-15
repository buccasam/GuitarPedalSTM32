// Tape Hack: just the sound of tape's saturation, cheaply.
//
// Name: Tape Hack
// Groups: Tape & Lo-Fi, Drive
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows (TapeHack)
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:
//   input     Input
//   output    Output
//   drywet    Dry/Wet
//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class AwTapeHack : public Effect {
public:
    explicit AwTapeHack(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[48];  // The plugin itself, made by Init()
};
