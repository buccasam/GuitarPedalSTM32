// Iron Oxide 5: mid-focused tape saturation with tape speed and flutter.
//
// Name: Iron Oxide 5
// Groups: Tape & Lo-Fi, Drive
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows (IronOxide5)
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:
//   inputtrim Input Trim
//   tapehigh  Tape High
//   tapelow   Tape Low
//   flutter   Flutter
//   noise     Noise
//   outputtrim Output Trim
//   invdrywet Inv/Dry/Wet
//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class AwIronOxide5 : public Effect {
public:
    explicit AwIronOxide5(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[6144];  // The plugin itself, made by Init()
};
