// To Vinyl 4: a record-cutting lathe's limits: side highs and groove wear.
//
// Name: To Vinyl 4
// Groups: Tape & Lo-Fi
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows (ToVinyl4)
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:
//   midhip    Mid HiP
//   sidehip   SideHiP
//   hlimit    H Limit
//   gvwear    Gv Wear
//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class AwToVinyl4 : public Effect {
public:
    explicit AwToVinyl4(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[1192];  // The plugin itself, made by Init()
};
