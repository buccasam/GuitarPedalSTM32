// Matrix Verb: a flexible reverb, from rooms to huge spaces.
//
// Name: Matrix Verb
// Groups: Reverb
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows (MatrixVerb)
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:
//   filter    Filter
//   damping   Damping
//   speed     Speed
//   vibrato   Vibrato
//   rmsize    RmSize
//   flavor    Flavor
//   drywet    Dry/Wet
//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class AwMatrixVerb : public Effect {
public:
    explicit AwMatrixVerb(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[1150248];  // The plugin itself, made by Init()
};
