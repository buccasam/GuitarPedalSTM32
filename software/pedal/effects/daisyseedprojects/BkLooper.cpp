#include "effects/daisyseedprojects/BkLooper.h"

#include <cmath>

namespace {

const char *const kOffOn[] = {"off", "on"};
const char *const kSpeedLabels[] = {"half", "normal", "double"};
enum { kRec, kSpeed, kReverse, kFade, kLevel, kClear };
const ParamDesc kParams[] = {
    {"rec", "Record", 0.0f, 1.0f, 0.0f, "", Curve::Stepped, kOffOn},
    {"speed", "Speed", 0.0f, 2.0f, 1.0f, "", Curve::Stepped, kSpeedLabels},
    {"reverse", "Reverse", 0.0f, 1.0f, 0.0f, "", Curve::Stepped, kOffOn},
    {"fade", "Fade", 0.0f, 1.0f, 0.0f, "", Curve::Linear},
    {"level", "Level", 0.0f, 1.5f, 1.0f, "", Curve::Linear},
    {"clear", "Clear", 0.0f, 1.0f, 0.0f, "", Curve::Stepped, kOffOn},
};

}  // namespace

const ParamDesc *BkLooper::Params(size_t &count) const
{
    count = sizeof(kParams) / sizeof(kParams[0]);
    return kParams;
}

void BkLooper::Init(float)
{
    length_ = recorded_ = 0;
    at_ = layer_ = 0.0f;
    recording_ = false;
}

void BkLooper::Update(const float *p, const Context &)
{
    if (p[kClear] >= 0.5f) {
        length_ = recorded_ = 0;
        at_ = 0.0f;
    }
    const bool rec = p[kRec] >= 0.5f && p[kClear] < 0.5f;
    if (recording_ && !rec && length_ == 0 && recorded_ > 0) {  // The first layer's end: from here it goes round
        length_ = recorded_;
        at_ = 0.0f;
    }
    recording_ = rec;
    const float step = (p[kSpeed] < 0.5f ? 0.5f : p[kSpeed] < 1.5f ? 1.0f : 2.0f) * (p[kReverse] >= 0.5f ? -1.0f : 1.0f);
    if (step != step_) at_ = floorf(at_);  // Back on a whole sample
    step_ = step;
    level_ = p[kLevel];
    keep_ = 1.0f - p[kFade];
}

void BkLooper::Process(float *buf, size_t frames)
{
    constexpr float kScale = 16384.0f;  // Room for layers to add up to 6 dB over full scale
    auto store = [](float x) { return (int16_t) (kScale * fmaxf(-1.99f, fminf(1.99f, x))); };
    for (size_t i = 0; i < frames; i++) {
        if (length_ == 0) {
            if (!recording_) continue;
            loop_[recorded_] = store(recorded_ < 240 ? buf[i] * (float) recorded_ / 240.0f : buf[i]);
            if (++recorded_ == kMax) {  // Full: start playing
                length_ = kMax;
                at_ = 0.0f;
            }
            continue;
        }
        const size_t a = (size_t) at_, b = a + 1 < length_ ? a + 1 : 0;
        const float f = at_ - (float) a;
        const float out = ((1.0f - f) * loop_[a] + f * loop_[b]) / kScale;
        layer_ += 0.005f * ((recording_ ? 1.0f : 0.0f) - layer_);
        if (layer_ > 0.001f && f == 0.0f) {  // At half speed it's on each sample twice
            loop_[a] = store((1.0f + layer_ * (keep_ - 1.0f)) * loop_[a] / kScale + layer_ * buf[i]);
            if (step_ == 2.0f || step_ == -2.0f) loop_[b] = loop_[a];  // And here it skips every other one
        }
        at_ += step_;
        if (at_ >= (float) length_) at_ -= (float) length_;
        if (at_ < 0.0f) at_ = fmaxf(0.0f, at_ + (float) length_);
        buf[i] += level_ * out;
    }
}
