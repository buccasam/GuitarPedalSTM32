// Biquad filters: the building block for low-pass, high-pass and band-pass effects.
//
// Biquad: one second-order section (12 dB/oct), coefficients from the RBJ "Audio EQ Cookbook",
// run in transposed direct form II. Set makes a low or high-pass; SetEq, an equaliser's band: a bell (Peak) or a shelf.
//
// BiquadCascade: 1..4 sections in series, for 12, 24, 36 or 48 dB/oct. The sections use Butterworth
// Q values, so with q = 0.707 the response is maximally flat (-3 dB at freq) at any slope. Raising q
// raises the Q of the last, most resonant section, which adds a peak just below freq.
#pragma once

enum class FilterType { Lowpass, Highpass };
enum class EqType { Peak, LowShelf, HighShelf };

class Biquad {
public:
    void Set(FilterType type, float freq, float q, float sampleRate);
    void SetEq(EqType type, float freq, float gainDb, float q, float sampleRate);
    void Reset() { z1_ = z2_ = 0.0f; }

    float Process(float x)
    {
        float y = b0_ * x + z1_;
        z1_ = b1_ * x - a1_ * y + z2_;
        z2_ = b2_ * x - a2_ * y;
        return y;
    }

private:
    float b0_ = 1.0f, b1_ = 0.0f, b2_ = 0.0f, a1_ = 0.0f, a2_ = 0.0f;
    float z1_ = 0.0f, z2_ = 0.0f;
};

class BiquadCascade {
public:
    static constexpr int kMaxStages = 4;

    // stages: 1..4 (12..48 dB/oct). freq is clamped to 10 Hz .. 0.45 x sampleRate.
    void Set(FilterType type, float freq, float q, int stages, float sampleRate);
    void Reset();

    float Process(float x)
    {
        for (int i = 0; i < stages_; i++) {
            x = stage_[i].Process(x);
        }
        return x;
    }

private:
    Biquad stage_[kMaxStages];
    int    stages_ = 1;
};
