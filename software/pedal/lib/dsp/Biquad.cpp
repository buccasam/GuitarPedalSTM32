#include "lib/dsp/Biquad.h"

#include <cmath>

void Biquad::Set(FilterType type, float freq, float q, float sampleRate)
{
    float w0 = 2.0f * 3.14159265f * freq / sampleRate;
    float cosw = cosf(w0);
    float alpha = sinf(w0) / (2.0f * q);
    float a0 = 1.0f + alpha;

    if (type == FilterType::Lowpass) {
        b0_ = (1.0f - cosw) * 0.5f / a0;
        b1_ = (1.0f - cosw) / a0;
    } else {
        b0_ = (1.0f + cosw) * 0.5f / a0;
        b1_ = -(1.0f + cosw) / a0;
    }
    b2_ = b0_;
    a1_ = -2.0f * cosw / a0;
    a2_ = (1.0f - alpha) / a0;
}

void Biquad::SetEq(EqType type, float freq, float gainDb, float q, float sampleRate)
{
    const float w0 = 2.0f * 3.14159265f * freq / sampleRate;
    const float cosw = cosf(w0), alpha = sinf(w0) / (2.0f * q);
    const float a = powf(10.0f, gainDb / 40.0f);
    float a0;

    if (type == EqType::Peak) {
        a0 = 1.0f + alpha / a;
        b0_ = 1.0f + alpha * a;
        b1_ = a1_ = -2.0f * cosw;
        b2_ = 1.0f - alpha * a;
        a2_ = 1.0f - alpha / a;
    } else {
        const float side = type == EqType::LowShelf ? 1.0f : -1.0f;  // A high shelf is a low one mirrored
        const float c = side * cosw, beta = 2.0f * sqrtf(a) * alpha;
        a0 = (a + 1.0f) + (a - 1.0f) * c + beta;
        b0_ = a * ((a + 1.0f) - (a - 1.0f) * c + beta);
        b1_ = side * 2.0f * a * ((a - 1.0f) - (a + 1.0f) * c);
        b2_ = a * ((a + 1.0f) - (a - 1.0f) * c - beta);
        a1_ = side * -2.0f * ((a - 1.0f) + (a + 1.0f) * c);
        a2_ = (a + 1.0f) + (a - 1.0f) * c - beta;
    }
    b0_ /= a0;
    b1_ /= a0;
    b2_ /= a0;
    a1_ /= a0;
    a2_ /= a0;
}

void BiquadCascade::Set(FilterType type, float freq, float q, int stages, float sampleRate)
{
    if (stages < 1) stages = 1;
    if (stages > kMaxStages) stages = kMaxStages;
    float maxFreq = 0.45f * sampleRate;
    if (freq < 10.0f) freq = 10.0f;
    if (freq > maxFreq) freq = maxFreq;

    // Sections switched on since last time start from silence
    for (int i = stages_; i < stages; i++) {
        stage_[i].Reset();
    }
    stages_ = stages;

    // Butterworth Q of section k (1..N) for order 2N: 1 / (2 cos(pi (2k - 1) / 4N)). The last one is the
    // most resonant; q scales it, relative to the 0.707 of a single flat section.
    for (int k = 1; k <= stages; k++) {
        float butterworthQ = 1.0f / (2.0f * cosf(3.14159265f * (float) (2 * k - 1) / (float) (4 * stages)));
        float stageQ = (k == stages) ? butterworthQ * q / 0.70710678f : butterworthQ;
        stage_[k - 1].Set(type, freq, stageQ, sampleRate);
    }
}

void BiquadCascade::Reset()
{
    for (Biquad &s : stage_) {
        s.Reset();
    }
}
