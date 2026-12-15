// Chrome Oxide: bright, hissy chrome cassette tape.
//
// Name: Chrome Oxide
// Groups: Tape & Lo-Fi
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows (ChromeOxide)
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:
//   intense   Intense
//   bias      Bias
//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class AwChromeOxide : public Effect {
public:
    explicit AwChromeOxide(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[184];  // The plugin itself, made by Init()
};
