#include "effects/daisyseedprojects/BkChopper.h"

#include <cmath>

namespace {

const char *const kSpeedLabels[] = {"half", "normal", "double"};

// A bar each, in sixteenths: x starts a note, - holds it, . rests
const char *const kPatterns[14] = {
    "xxxxxxxxxxxxxxxx",
    "x.x.x.x.x.x.x.x.",
    "x-x-x-x-x-x-x-x-",
    "x...x...x...x...",
    "x---x---x---x---",
    "xx..xx..xx..xx..",
    "xxx.xxx.xxx.xxx.",
    "x-xxx-xxx-xxx-xx",
    "x---x-x-x---x-x-",
    "xx-x-xx-x-xx-x-x",
    "x-x---x-x---x-x-",
    "xxxxxxx-xxxxxxx-",
    "x-xxxxxxx-xxxxxx",
    "x--x--x-x--x--x-",
};
enum { kPattern, kSpeed, kDuty, kDepth };
const ParamDesc kParams[] = {
    {"pattern", "Pattern", 1.0f, 14.0f, 7.0f, "", Curve::Stepped},
    {"speed", "Speed", 0.0f, 2.0f, 1.0f, "", Curve::Stepped, kSpeedLabels},
    {"duty", "Duty", 0.05f, 1.0f, 0.6f, "", Curve::Linear},
    {"depth", "Depth", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
};

}  // namespace

const ParamDesc *BkChopper::Params(size_t &count) const
{
    count = sizeof(kParams) / sizeof(kParams[0]);
    return kParams;
}

void BkChopper::Init(float sampleRate)
{
    sampleRate_ = sampleRate;
    sync_.Reset();
    phase_ = 0.0f;
    gain_ = 1.0f;
    smooth_ = 1.0f - expf(-1.0f / (0.002f * sampleRate));
}

void BkChopper::Update(const float *p, const Context &ctx)
{
    sync_.Advance(ctx);
    const float beats = p[kSpeed] < 0.5f ? 8.0f : p[kSpeed] < 1.5f ? 4.0f : 2.0f;  // A bar's length
    phase_ = sync_.StartPhase(ctx, beats);
    inc_ = ctx.bpm / (60.0f * beats * sampleRate_);
    pattern_ = (int) lroundf(p[kPattern]) - 1;
    duty_ = p[kDuty];
    depth_ = p[kDepth];
}

void BkChopper::Process(float *buf, size_t frames)
{
    const char *pattern = kPatterns[pattern_];
    for (size_t i = 0; i < frames; i++) {
        const float at = 16.0f * phase_;
        phase_ += inc_;
        if (phase_ >= 1.0f) phase_ -= 1.0f;
        int start = (int) at & 15, end = start + 1;
        while (pattern[start] == '-') start--;
        while (end < 16 && pattern[end] == '-') end++;
        const bool on = pattern[start] == 'x' && at - (float) start < duty_ * (float) (end - start);
        gain_ += smooth_ * ((on ? 1.0f : 1.0f - depth_) - gain_);
        buf[i] *= gain_;
    }
}
