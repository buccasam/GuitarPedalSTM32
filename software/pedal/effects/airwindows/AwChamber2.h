// Chamber 2: an echo chamber tuned by the golden ratio.
//
// Name: Chamber 2
// Groups: Reverb
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows (Chamber2)
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:
//   delay     Delay
//   regen     Regen
//   thick     Thick
//   wet       Wet
//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class AwChamber2 : public Effect {
public:
    explicit AwChamber2(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[2080456];  // The plugin itself, made by Init()
};
