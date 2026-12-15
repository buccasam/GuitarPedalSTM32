// Pitch Delay: a tape delay whose repeats shift in pitch.
//
// Name: Pitch Delay
// Groups: Delay, Pitch
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows (PitchDelay)
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:
//   time      Time
//   regen     Regen
//   freq      Freq
//   reso      Reso
//   pitch     Pitch
//   drywet    Dry/Wet
//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class AwPitchDelay : public Effect {
public:
    explicit AwPitchDelay(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[1411960];  // The plugin itself, made by Init()
};
