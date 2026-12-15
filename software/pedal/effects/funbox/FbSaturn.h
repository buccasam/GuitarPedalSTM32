// Saturn: a spectral delay: every frequency has a delay of its own, so notes smear, bloom and cascade.
//
// Name: Saturn
// Groups: Delay, Ambient
// Source: FunBox
// Upstream: https://github.com/GuitarML/FunBox (software/Saturn/saturn.cpp)
// License: MIT (rewritten for this engine)
//
// Written anew after its idea. Set mix to 0.5 or less: at 1 only the repeats sound. Uses 560 KB of RAM.
//
// Parameters:
//   time      20..1300 ms
//   tilt      -1..1           Highs come sooner (-) or later (+) than lows
//   scatter   0..1            Every frequency at a time of its own
//   feedback  0..0.95
//   low       20..5000 Hz     Nothing below this
//   high      200..12000 Hz   Nothing above this
#pragma once

#include "lib/Module.h"
#include "lib/dsp/Stft.h"

class FbSaturn : public Effect {
public:
    using Effect::Effect;

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    static constexpr size_t kSize = 1024, kBins = kSize / 4;  // Up to 12 kHz
    static constexpr size_t kLength = 256;                    // Frames: 1.36 s
    using Spectrum = Stft<kSize, 4>;
    Spectrum stft_;
    float    re_[kBins][kLength] = {}, im_[kBins][kLength] = {};
    size_t   at_ = 0;
    float    sampleRate_ = 48000.0f;
    float    time_ = 94.0f, tilt_ = 0.0f, scatter_ = 0.0f, feedback_ = 0.0f;  // time_ in frames
    size_t   low_ = 1, high_ = kBins;
};
