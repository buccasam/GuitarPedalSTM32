// Reverb: a simple, good all-round reverb.
//
// Name: Reverb
// Groups: Reverb
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows (Reverb)
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:
//   big       Big
//   wet       Wet
//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class AwReverb : public Effect {
public:
    explicit AwReverb(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[1150224];  // The plugin itself, made by Init()
};
