// Doublelay: two detuned delays: doubling and slapback.
//
// Name: Doublelay
// Groups: Delay
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows (Doublelay)
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:
//   detune    Detune
//   delayl    Delay L
//   delayr    Delay R
//   feedbk    Feedbk
//   drywet    Dry/Wet
//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class AwDoublelay : public Effect {
public:
    explicit AwDoublelay(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[849224];  // The plugin itself, made by Init()
};
