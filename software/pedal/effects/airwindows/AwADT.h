// ADT: artificial double tracking, as on tape.
//
// Name: ADT
// Groups: Delay, Modulation
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows (ADT)
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:
//   headrm    Headrm
//   adelay    A Delay
//   alevel    A Level
//   bdelay    B Delay
//   blevel    B Level
//   output    Output
//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class AwADT : public Effect {
public:
    explicit AwADT(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[160088];  // The plugin itself, made by Init()
};
