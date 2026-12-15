// Venus: a spectral reverb: holds the energy of each frequency and lets it drift away, a smooth, endless pad.
//
// Name: Venus
// Groups: Reverb, Ambient, Pitch
// Source: FunBox
// Upstream: https://github.com/GuitarML/FunBox (software/Venus/venus.cpp)
// License: MIT (rewritten for this engine)
//
// Differs from the original: energy that shimmers or drifts leaves its old place, so no setting runs away, and the decay
// is in seconds. Its pieces are half as long, so it costs half the CPU and starts sooner (about 50 ms late).
//
// Parameters:
//   decay    0.3..30 s
//   damp     200..16000 Hz   Highs above this are quieter
//   shimmer  0..1            How much moves on to the octave
//   octave   up, down, both
//   detune   0..1            How much leaks to its neighbours: blurs the pitch
//   freeze   off, on         Holds the sound for ever
#pragma once

#include <cstdint>

#include "lib/Module.h"
#include "lib/dsp/Stft.h"

class FbVenus : public Effect {
public:
    using Effect::Effect;

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    static constexpr size_t kSize = 2048;
    using Spectrum = Stft<kSize, 4, 10>;  // Its work on a bin is heavy
    Spectrum stft_;
    float    energy_[kSize / 2 + 2] = {};
    float    sampleRate_ = 48000.0f;
    float    decay_ = 0.0f, keep_ = 0.9f;
    float    damp_ = 128.0f;                          // In bins
    float    up_ = 0.0f, down_ = 0.0f, leak_ = 0.0f;  // Shares of each bin's energy that move, per frame
    bool     frozen_ = false;
    uint32_t random_ = 1;
};
