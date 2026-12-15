// Cosmos: an endless space reverb.
//
// Name: Cosmos
// Groups: Reverb, Ambient
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows (kCosmos)
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:
//   regen     Regen
//   derez     Derez
//   filter    Filter
//   earlyrf   EarlyRF
//   predlay   Predlay
//   drywet    Dry/Wet
//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class AwKCosmos : public Effect {
public:
    explicit AwKCosmos(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[1557072];  // The plugin itself, made by Init()
};
