// Bit Glitter: an old sampler: grainy, glittering bit reduction.
//
// Name: Bit Glitter
// Groups: Tape & Lo-Fi
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows (BitGlitter)
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:
//   input     Input
//   glitter   Glitter
//   output    Output
//   drywet    Dry/Wet
//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class AwBitGlitter : public Effect {
public:
    explicit AwBitGlitter(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[200];  // The plugin itself, made by Init()
};
