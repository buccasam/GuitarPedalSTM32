// Crunchy Groove Wear: groove wear with the crunch left in.
//
// Name: Crunchy Groove Wear
// Groups: Tape & Lo-Fi
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows (CrunchyGrooveWear)
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:
//   freq      Freq
//   apply     Apply
//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class AwCrunchyGrooveWear : public Effect {
public:
    explicit AwCrunchyGrooveWear(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[1624];  // The plugin itself, made by Init()
};
