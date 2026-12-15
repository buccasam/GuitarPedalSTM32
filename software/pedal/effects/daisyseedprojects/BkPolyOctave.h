// Poly Octave: octaves up and down that follow whole chords, like an organ or a twelve-string.
//
// Name: Poly Octave
// Groups: Pitch
// Source: DaisySeedProjects
// Upstream: https://github.com/bkshepherd/DaisySeedProjects (Software/GuitarPedal/Effect-Modules/polyoctave_module.cpp)
// License: MIT (rewritten for this engine)
//
// The octaves come from schult/terrarium-poly-octave (Steven Schulteis, MIT). Leave mix at 1 and use dry: what goes
// around it would be 6 samples ahead.
//
// Parameters:
//   up     0..1   An octave up
//   down   0..1   An octave down
//   down2  0..1   Two octaves down
//   dry    0..1   What you play
#pragma once

#include "lib/Module.h"
#include "lib/dsp/Biquad.h"

class BkPolyOctave : public Effect {
public:
    using Effect::Effect;

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    // A narrow slice of the sound as a rotating (complex) signal: turning it twice as fast is an octave up, half as fast
    // an octave down
    struct Band {
        float d0, d1r, d1i, d2r, d2i, c1r, c1i, c2r, c2i;  // Its filter
        float s1r, s1i, s2r, s2i, yi, downi;               // And its state
        float sign1, sign2;                                // Which half-turn the lower octaves are on
    };
    static constexpr int kBands = 80, kRatio = 6;  // It all runs at a sixth of the rate: 8 kHz

    float Octaves(float x);
    void  Step();

    Band   bands_[kBands] = {};
    Biquad shelf_[2];
    float  in_[kRatio] = {}, out_[kRatio] = {};  // Works in sixes, which makes it 6 samples late
    int    n_ = 0;
    float  lineDown1_[21] = {}, lineDown2_[15] = {}, lineUp1_[25] = {}, lineUp2_[11] = {};  // The resampling filters' inputs
    float  up_ = 0.0f, down_ = 0.0f, downTwo_ = 0.0f, dry_ = 0.0f;
};
