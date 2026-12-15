#include "effects/daisyseedprojects/BkMultiTap.h"

namespace {

enum { kTime, kFeedback, kTap2, kTap3, kLevel1, kLevel2, kLevel3 };
const ParamDesc kParams[] = {
    {"time", "Time", 20.0f, 1300.0f, 400.0f, "ms", Curve::Log},
    {"feedback", "Feedback", 0.0f, 0.95f, 0.35f, "", Curve::Linear},
    {"tap2", "Tap 2", 0.1f, 2.0f, 0.75f, "x", Curve::Linear},
    {"tap3", "Tap 3", 0.1f, 2.0f, 1.5f, "x", Curve::Linear},
    {"level1", "Level 1", 0.0f, 1.0f, 0.7f, "", Curve::Linear},
    {"level2", "Level 2", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"level3", "Level 3", 0.0f, 1.0f, 0.4f, "", Curve::Linear},
};

}  // namespace

const ParamDesc *BkMultiTap::Params(size_t &count) const
{
    count = sizeof(kParams) / sizeof(kParams[0]);
    return kParams;
}

void BkMultiTap::Init(float sampleRate)
{
    sampleRate_ = sampleRate;
    line_.Clear();
    for (float &a : at_) a = 0.0f;
}

void BkMultiTap::Update(const float *p, const Context &)
{
    const float time = 0.001f * p[kTime] * sampleRate_;
    const float ratio[kTaps] = {1.0f, p[kTap2], p[kTap3]}, level[kTaps] = {p[kLevel1], p[kLevel2], p[kLevel3]};
    for (int t = 0; t < kTaps; t++) {
        target_[t] = time * ratio[t];
        if (at_[t] == 0.0f) at_[t] = target_[t];
        level_[t] = level[t];
    }
    feedback_ = p[kFeedback];
}

void BkMultiTap::Process(float *buf, size_t frames)
{
    for (size_t i = 0; i < frames; i++) {
        float tap[kTaps], wet = 0.0f;
        for (int t = 0; t < kTaps; t++) {
            at_[t] += 0.0002f * (target_[t] - at_[t]);  // Glides there, like a tape speeding up
            tap[t] = line_.Read(at_[t]);
            wet += level_[t] * tap[t];
        }
        line_.Write(buf[i] + feedback_ * tap[0]);
        buf[i] = wet;
    }
}
