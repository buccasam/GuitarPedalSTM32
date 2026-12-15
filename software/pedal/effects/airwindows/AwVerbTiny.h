// Verb Tiny: a tiny, efficient room.
//
// Name: Verb Tiny
// Groups: Reverb
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows (VerbTiny)
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:
//   replace   Replace
//   derez     Derez
//   filter    Filter
//   wider     Wider
//   drywet    Dry/Wet
//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class AwVerbTiny : public Effect {
public:
    explicit AwVerbTiny(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[299528];  // The plugin itself, made by Init()
};
