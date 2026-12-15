// Plate 140: an EMT 140 style plate.
//
// Name: Plate 140
// Groups: Reverb
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows (kPlate140)
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:
//   input     Input
//   regen     Regen
//   derez     DeRez
//   predlay   Predlay
//   wetness   Wetness
//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class AwKPlate140 : public Effect {
public:
    explicit AwKPlate140(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[683608];  // The plugin itself, made by Init()
};
