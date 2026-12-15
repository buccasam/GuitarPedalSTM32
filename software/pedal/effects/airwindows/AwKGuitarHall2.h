// Guitar Hall: a hall made for electric guitar.
//
// Name: Guitar Hall
// Groups: Reverb
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows (kGuitarHall2)
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:
//   regen     Regen
//   derez     Derez
//   filter    Filter
//   earlyrf   EarlyRF
//   positin   Positin
//   drywet    Dry/Wet
//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class AwKGuitarHall2 : public Effect {
public:
    explicit AwKGuitarHall2(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[340208];  // The plugin itself, made by Init()
};
