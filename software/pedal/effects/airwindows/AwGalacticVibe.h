// Galactic Vibe: the slow, deep vibrato inside Galactic, on its own.
//
// Name: Galactic Vibe
// Groups: Modulation
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows (GalacticVibe)
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:
//   drift     Drift
//   drywet    Dry/Wet
//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class AwGalacticVibe : public Effect {
public:
    explicit AwGalacticVibe(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[49872];  // The plugin itself, made by Init()
};
