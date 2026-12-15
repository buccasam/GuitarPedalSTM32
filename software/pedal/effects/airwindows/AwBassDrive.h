// Bass Drive: a bass preamp drive: presence, highs, mids, lows and drive.
//
// Name: Bass Drive
// Groups: Drive
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows (BassDrive)
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:
//   presnce   Presnce
//   high      High
//   mid       Mid
//   low       Low
//   drive     Drive
//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class AwBassDrive : public Effect {
public:
    explicit AwBassDrive(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[1856];  // The plugin itself, made by Init()
};
