// Weight: a focused boost of the very lowest notes.
//
// Name: Weight
// Groups: EQ & Filters
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows (Weight)
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:
//   freq      Freq
//   weight    Weight
//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class AwWeight : public Effect {
public:
    explicit AwWeight(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[336];  // The plugin itself, made by Init()
};
