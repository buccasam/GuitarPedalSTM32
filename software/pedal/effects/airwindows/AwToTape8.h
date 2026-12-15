// To Tape 8: a full tape machine: saturation, head bump, flutter, Dubly.
//
// Name: To Tape 8
// Groups: Tape & Lo-Fi
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows (ToTape8)
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:
//   input     Input
//   tilt      Tilt
//   shape     Shape
//   flutter   Flutter
//   flutspd   FlutSpd
//   bias      Bias
//   headbmp   HeadBmp
//   headfrq   HeadFrq
//   output    Output
//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class AwToTape8 : public Effect {
public:
    explicit AwToTape8(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[16968];  // The plugin itself, made by Init()
};
