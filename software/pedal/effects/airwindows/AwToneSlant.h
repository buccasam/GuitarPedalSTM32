// Tone Slant: tilts the whole tone, darker or brighter.
//
// Name: Tone Slant
// Groups: EQ & Filters
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows (ToneSlant)
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:
//   voicing   Voicing
//   highs     Highs
//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class AwToneSlant : public Effect {
public:
    explicit AwToneSlant(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[2496];  // The plugin itself, made by Init()
};
