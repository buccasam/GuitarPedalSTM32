// Bass Poly Saw: every note of a chord or double stop on the bass turned into a saw, with no pitch detection.
//
// Name: Bass Poly Saw
// Groups: Pitch
//
// The bass is split into narrow bands, two semitones apart from 36 Hz to 1.2 kHz, each a rotating (complex) signal
// (as Poly Octave does for guitar). A band holding a note's fundamental turns at that note's frequency, so its angle
// drives a saw at exactly the note's pitch and phase, following bends; its size is the note's level. A band is
// played when it's a peak among its neighbours, loud enough against the loudest, and not a harmonic of a lower peak
// (an octave, a 12th, two octaves ... above one: the harmonic sieve), so a chord's notes each become a saw and their
// harmonics don't. An octave double stop is heard as its lower note.
//
// The bands at the bottom are a few Hz wide, so they take a while to fill (~30 ms for the low E: the time a band
// that narrow needs to tell neighbouring notes apart). The start sound covers it, as in Bass Synth: the bass itself
// (or nothing), fading out as the saws come in.
//
// Parameters:
//   start   none, dry
//   floor   -40..-6 dB  A peak quieter than this against the loudest isn't a note
//   octave  -1, 0       The saws an octave down (each band's angle halved, as Poly Octave does)
//   tone    100..12000 Hz
//   level   -24..+12 dB
//   dry     0..1
#pragma once

#include "lib/Module.h"
#include "lib/dsp/Biquad.h"
#include "lib/dsp/DbGain.h"

class BassPolySaw : public Effect {
public:
    using Effect::Effect;

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

    // For tools: the bands playing now (weight > 0), as their centre note (MIDI) and level; returns how many
    int Playing(float *midi, float *level, int most) const;

protected:
    void Process(float *buf, size_t frames) override;

private:
    static constexpr int kBands = 31;  // 36 Hz x 2^(k/6): up to ~1.2 kHz

    struct Band {
        float cr, ci, g;          // One complex pole (twice: two in a row), and its gain
        float ar, ai, br, bi;     // The two stages' states
        float mag = 0.0f;         // Smoothed size
        float weight = 0.0f;      // How much of its saw is heard: 0..1, eased
        float lastT = 0.0f;       // Its saw's position last sample, 0..1 (to find the wrap)
        float halfSign = 1.0f;    // Octave down: which half-turn
        float lastI = 0.0f;
        float inc = 0.0f;         // Its centre frequency, cycles a sample (the saw's antialiasing width)
        bool  on = false;
    };

    void Choose();

    Band   bands_[kBands];
    float  sampleRate_ = 48000.0f;
    int    start_ = 1, octave_ = 0;
    float  floor_ = 0.05f, level_ = 1.0f, dry_ = 0.0f;
    DbGain levelDb_;
    Biquad tone_;
    float  toneHz_ = -1.0f;
    float  magCoef_ = 0.0f, upStep_ = 0.0f, downStep_ = 0.0f;
    float  env_ = 0.0f, envRelease_ = 0.0f;
    int    count_ = 0;
};
