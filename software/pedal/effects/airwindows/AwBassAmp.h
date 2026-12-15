// Bass Amp: a bass amp with a subharmonic.
//
// Name: Bass Amp
// Groups: Amp & Cab
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows (BassAmp)
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:
//   high      High
//   dry       Dry
//   dub       Dub
//   sub       Sub
//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class AwBassAmp : public Effect {
public:
    explicit AwBassAmp(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[960];  // The plugin itself, made by Init()
};
