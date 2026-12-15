// Ring Modulator: a ring modulator, with a soar control for quiet sounds.
//
// Name: Ring Modulator
// Groups: Modulation
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows (RingModulator)
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:
//   freq      Freq
//   pb        Freq
//   soar      Soar
//   drywet    Dry/Wet
//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class AwRingModulator : public Effect {
public:
    explicit AwRingModulator(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[104];  // The plugin itself, made by Init()
};
