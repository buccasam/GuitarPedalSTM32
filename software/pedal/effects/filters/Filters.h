// Low-pass, high-pass and band-pass filters, built on BiquadCascade (lib/dsp/Biquad.h).
//
// Name: Lpf = Low-pass (LPF), Hpf = High-pass (HPF), Bpf = Band-pass (BPF)
// Groups: EQ & Filters
//
// Lpf, Hpf parameters:
//   freq   20..20000 Hz       Cutoff (-3 dB point when q = 0.707)
//   q      0.5..10            0.707 = flat; higher adds a resonant peak at the cutoff
//   slope  12, 24, 36, 48 dB/oct
//   gain   -24..+24 dB        Output gain
//
// Bpf: a high-pass at freq followed by a low-pass at freq2, so it passes the band between them.
//   freq   20..20000 Hz       Low edge
//   freq2  20..20000 Hz       High edge (kept at or above freq)
//   q, slope, gain            As above, for both edges
// A very narrow band (freq2 close to freq) loses level, as the two edges overlap.
//
// Cost: one biquad per 12 dB/oct (Bpf: two). Coefficients are only recalculated when a parameter changes.
#pragma once

#include "lib/Module.h"
#include "lib/dsp/Biquad.h"
#include "lib/dsp/DbGain.h"

// Lpf and Hpf share everything but the filter type.
class PassFilter : public Effect {
public:
    PassFilter(const char *name, FilterType type) : Effect(name), type_(type) {}

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    FilterType    type_;
    BiquadCascade filter_;
    float sampleRate_ = 48000.0f;
    float freq_ = -1.0f, q_ = -1.0f;  // Last values used for the coefficients
    int   stages_ = -1;
    float gainTarget_ = 1.0f, gain_ = 1.0f;
    DbGain dbGain_;
    bool  primed_ = false;
};

class Lpf : public PassFilter {
public:
    explicit Lpf(const char *name) : PassFilter(name, FilterType::Lowpass) {}
};

class Hpf : public PassFilter {
public:
    explicit Hpf(const char *name) : PassFilter(name, FilterType::Highpass) {}
};

class Bpf : public Effect {
public:
    using Effect::Effect;

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    BiquadCascade highpass_, lowpass_;
    float sampleRate_ = 48000.0f;
    float freq_ = -1.0f, freq2_ = -1.0f, q_ = -1.0f;
    int   stages_ = -1;
    float gainTarget_ = 1.0f, gain_ = 1.0f;
    DbGain dbGain_;
    bool  primed_ = false;
};
