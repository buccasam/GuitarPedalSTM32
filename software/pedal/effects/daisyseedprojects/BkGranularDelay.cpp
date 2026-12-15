#include "effects/daisyseedprojects/BkGranularDelay.h"

#include <cmath>

namespace {

const char *const kOffOn[] = {"off", "on"};
enum { kPitch, kSize, kDelay, kSpray, kFeedback, kFreeze };
const ParamDesc kParams[] = {
    {"pitch", "Pitch", -24.0f, 24.0f, 12.0f, "st", Curve::Stepped},
    {"size", "Size", 20.0f, 500.0f, 120.0f, "ms", Curve::Log},
    {"delay", "Delay", 0.0f, 1000.0f, 100.0f, "ms", Curve::Linear},
    {"spray", "Spray", 0.0f, 500.0f, 40.0f, "ms", Curve::Linear},
    {"feedback", "Feedback", 0.0f, 0.9f, 0.3f, "", Curve::Linear},
    {"freeze", "Freeze", 0.0f, 1.0f, 0.0f, "", Curve::Stepped, kOffOn},
};

}  // namespace

const ParamDesc *BkGranularDelay::Params(size_t &count) const
{
    count = sizeof(kParams) / sizeof(kParams[0]);
    return kParams;
}

void BkGranularDelay::Init(float sampleRate)
{
    sampleRate_ = sampleRate;
    line_.Clear();
    for (int g = 0; g < kGrains; g++) grains_[g] = {(float) g / kGrains, 48000.0f};
    random_ = 1;
}

void BkGranularDelay::Update(const float *p, const Context &)
{
    if (semitones_ != p[kPitch]) {
        semitones_ = p[kPitch];
        ratio_ = exp2f(semitones_ / 12.0f);
    }
    size_ = 0.001f * p[kSize] * sampleRate_;
    delay_ = 0.001f * p[kDelay] * sampleRate_;
    // Pitched grains always stray a little: in step, they would cancel each other out at some notes
    spray_ = 0.001f * (ratio_ == 1.0f ? p[kSpray] : fmaxf(p[kSpray], 10.0f)) * sampleRate_;
    feedback_ = p[kFeedback];
    frozen_ = p[kFreeze] >= 0.5f;
}

void BkGranularDelay::Process(float *buf, size_t frames)
{
    const float step = 1.0f / size_;
    // Frozen, the sound stands still under the grains; otherwise it moves on by a sample each time
    const float drift = (frozen_ ? 0.0f : 1.0f) - ratio_;
    for (size_t i = 0; i < frames; i++) {
        float wet = 0.0f;
        for (Grain &g : grains_) {
            g.phase += step;
            if (g.phase >= 1.0f) {
                g.phase -= 1.0f;
                g.delay = 4.0f + delay_ + spray_ * Random() + fmaxf(0.0f, -drift) * size_;  // A fast grain mustn't run out of sound
            }
            g.delay += drift;
            wet += (0.5f + 0.5f * SinCycle(g.phase - 0.25f)) * line_.Read(g.delay);
        }
        wet *= 2.0f / kGrains;
        if (!frozen_) line_.Write(tanhf(buf[i] + feedback_ * wet));
        buf[i] = wet;
    }
}

// 0..1
float BkGranularDelay::Random()
{
    random_ = 1664525u * random_ + 1013904223u;
    return (float) (random_ >> 8) * (1.0f / 16777216.0f);
}
