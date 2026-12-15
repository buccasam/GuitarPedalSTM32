// Purest Echo: four clean echo taps, nothing added.
//
// Name: Purest Echo
// Groups: Delay
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows (PurestEcho)
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:
//   time      Time
//   tap1      Tap 1
//   tap2      Tap 2
//   tap3      Tap 3
//   tap4      Tap 4
//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class AwPurestEcho : public Effect {
public:
    explicit AwPurestEcho(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[1048624];  // The plugin itself, made by Init()
};
