// Tape Delay 2: a tape echo with a resonant filter in its repeats.
//
// Name: Tape Delay 2
// Groups: Delay, Tape & Lo-Fi
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows (TapeDelay2)
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:
//   time      Time
//   regen     Regen
//   freq      Freq
//   reso      Reso
//   flutter   Flutter
//   drywet    Dry/Wet
//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class AwTapeDelay2 : public Effect {
public:
    explicit AwTapeDelay2(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[1411944];  // The plugin itself, made by Init()
};
