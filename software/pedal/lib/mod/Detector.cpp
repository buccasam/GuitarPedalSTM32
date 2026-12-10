#include "lib/mod/Detector.h"

#include <cmath>

namespace {

const char *const kOnLabels[] = {"off", "on"};

enum { kWindow, kReset, kFloor };
const ParamDesc kParams[] = {
    {"window", "RMS window",          1.0f,    50.0f,  5.0f,   "ms", Curve::Log},
    {"reset",  "Reset after trigger", 0.0f,    1.0f,   1.0f,   "",   Curve::Stepped, kOnLabels},
    {"floor",  "Floor",               -120.0f, -40.0f, -80.0f, "dB", Curve::Linear},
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
    refill_ = 0;
}

void Detector::Update(const float *p, const Context &)
{
    reset_ = lroundf(p[kReset]) == 1;
    floorPow_ = p[kFloor] <= -119.5f ? 0.0f : powf(10.0f, p[kFloor] / 10.0f);
    size_t window = (size_t) lroundf(p[kWindow] * sampleRate_ / 1000.0f);
    window = window < 1 ? 1 : window > kMaxWindow ? kMaxWindow : window;
    if (window != window_) {
        // The window's sum again, over its new length: the last `window` squares
        window_ = window;
        if (refill_ > window_) refill_ = window_;
        sum_ = 0.0;
        for (size_t i = 1; i <= window_; i++) sum_ += squares_[(at_ + kMaxWindow - i) % kMaxWindow];
    }
}

void Detector::Triggered()
{
    if (!reset_) return;
    // Empty the window: zeros in place of the squares in it, so the sum stays the sum of what's in it
    for (size_t i = 1; i <= window_; i++) squares_[(at_ + kMaxWindow - i) % kMaxWindow] = 0.0f;
    sum_ = 0.0;
    refill_ = window_;
}

void Detector::Process(const float *in, size_t frames)
{
    const float inv = 1.0f / (float) window_;
    for (size_t i = 0; i < frames; i++) {
        // Sliding sum of squares: add the new sample, drop the one leaving the window
        float sq = 0.5f * Quadrature(in[i]);  // Halved: a sine's level is then its RMS, as usual
        if (sq < floorPow_) sq = 0.0f;         // Under the floor: silence
        size_t leaving = (at_ + kMaxWindow - window_) % kMaxWindow;
        sum_ += (double) sq - (double) squares_[leaving];
        if (sum_ < 0.0) sum_ = 0.0;
        float pow = (float) sum_ * inv;
        settled_[i] = refill_ == 0;
        if (refill_ > 0) refill_--;
        squares_[at_] = sq;
        at_ = (at_ + 1) % kMaxWindow;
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
