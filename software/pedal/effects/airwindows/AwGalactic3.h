// Galactic 3: a vast, shimmering pad reverb for endless sustain.
//
// Name: Galactic 3
// Groups: Reverb, Ambient
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows (Galactic3)
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:
//   replace   Replace
//   brightns  Brightns
//   detune    Detune
//   derez     Derez
//   bigness   Bigness
//   drywet    Dry/Wet
//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class AwGalactic3 : public Effect {
public:
    explicit AwGalactic3(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[1056904];  // The plugin itself, made by Init()
};
