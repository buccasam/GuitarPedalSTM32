// Nonlinear Space: a reverb whose decay depends on how loud it is.
//
// Name: Nonlinear Space
// Groups: Reverb
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows (NonlinearSpace)
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:
//   smprate   SmpRate: 16K, 32K, 44.1K, 48K, 64K, 88.2K, 96K
//   livenes   Livenes
//   treble    Treble
//   bass      Bass
//   nonlin    Nonlin
//   drywet    Dry/Wet
//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class AwNonlinearSpace : public Effect {
public:
    explicit AwNonlinearSpace(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[1192608];  // The plugin itself, made by Init()
};
