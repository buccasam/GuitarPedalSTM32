// Pocket Verbs: six small reverbs, from a chamber to a gate.
//
// Name: Pocket Verbs
// Groups: Reverb
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows (PocketVerbs)
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:
//   type      Type: Chamber, Spring, Tiled, Room, Stretch, Zarathu
//   size      Size
//   gating    Gating
//   drywet    Dry/Wet
//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class AwPocketVerbs : public Effect {
public:
    explicit AwPocketVerbs(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[7569192];  // The plugin itself, made by Init()
};
