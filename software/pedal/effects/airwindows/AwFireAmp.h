// Fire Amp: a high-gain amp and cab, tight and modern.
//
// Name: Fire Amp
// Groups: Amp & Cab
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows (FireAmp)
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:
//   gain      Gain
//   tone      Tone
//   output    Output
//   drywet    Dry/Wet
//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class AwFireAmp : public Effect {
public:
    explicit AwFireAmp(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[10952];  // The plugin itself, made by Init()
};
