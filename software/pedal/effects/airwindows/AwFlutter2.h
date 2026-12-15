// Flutter 2: tape flutter: the pitch wobble of a worn transport.
//
// Name: Flutter 2
// Groups: Modulation, Tape & Lo-Fi
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows (Flutter2)
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:
//   flutter   Flutter
//   speed     Speed
//   drywet    Dry/Wet
//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class AwFlutter2 : public Effect {
public:
    explicit AwFlutter2(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[16120];  // The plugin itself, made by Init()
};
