// Vibrato: pitch vibrato, with FM of its own speed.
//
// Name: Vibrato
// Groups: Modulation
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows (Vibrato)
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:
//   speed     Speed
//   depth     Depth
//   fmspeed   FMSpeed
//   fmdepth   FMDepth
//   invwet    Inv/Wet
//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class AwVibrato : public Effect {
public:
    explicit AwVibrato(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[262328];  // The plugin itself, made by Init()
};
