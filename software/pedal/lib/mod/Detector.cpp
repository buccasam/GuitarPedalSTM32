#include "lib/mod/Detector.h"

#include <cmath>

namespace {

const ParamDesc kParams[] = {
    {"window", "RMS window", 1.0f, 50.0f, 5.0f, "ms", Curve::Log},
};

}  // namespace

const ParamDesc *Detector::Params(size_t &count) const
{
    count = sizeof(kParams) / sizeof(kParams[0]);
    return kParams;
}

void Detector::Init(float sampleRate)
{
    sampleRate_ = sampleRate;
    for (float &s : squares_) s = 0.0f;
    sum_ = 0.0;
    at_ = 0;
}

void Detector::Update(const float *p, const Context &)
{
    size_t window = (size_t) lroundf(p[0] * sampleRate_ / 1000.0f);
    window = window < 1 ? 1 : window > kMaxWindow ? kMaxWindow : window;
    if (window != window_) {
        // The window's sum again, over its new length: the last `window` squares
        window_ = window;
        sum_ = 0.0;
        for (size_t i = 1; i <= window_; i++) sum_ += squares_[(at_ + kMaxWindow - i) % kMaxWindow];
    }
}

void Detector::Process(const float *in, size_t frames)
{
    const float inv = 1.0f / (float) window_;
    for (size_t i = 0; i < frames; i++) {
        // Sliding sum of squares: add the new sample, drop the one leaving the window
        float sq = 0.5f * Quadrature(in[i]);  // Halved: a sine's level is then its RMS, as usual
        size_t leaving = (at_ + kMaxWindow - window_) % kMaxWindow;
        sum_ += (double) sq - (double) squares_[leaving];
        if (sum_ < 0.0) sum_ = 0.0;
        squares_[at_] = sq;
        at_ = (at_ + 1) % kMaxWindow;
        float pow = (float) sum_ * inv;
        if (pow > maxPow_) maxPow_ = pow;
        power_[i] = pow;
    }
}

float Detector::Quadrature(float x)
{
    float i = x, q = qDelay_;
    qDelay_ = x;
    for (Allpass &a : pathI_) i = a.Run(i);
    for (Allpass &a : pathQ_) q = a.Run(q);
    return i * i + q * q;
}

float Detector::LevelDb() const
{
    double pow = sum_ / (double) window_;
    return pow > 1e-12 ? 10.0f * log10f((float) pow) : -120.0f;
}

float Detector::PeakLevelDb()
{
    float pow = maxPow_;
    maxPow_ = 0.0f;
    return pow > 1e-12f ? 10.0f * log10f(pow) : -120.0f;
}
