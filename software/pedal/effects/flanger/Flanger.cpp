#include "effects/flanger/Flanger.h"

#include <cmath>

namespace {

const char *const kShapeLabels[] = {"triangle", "sine"};

enum { kRate, kSync, kDepth, kDelay, kFeedback, kShape };
const ParamDesc kParams[] = {
    {"rate",     "Rate",     0.02f,  5.0f,  0.25f, "Hz", Curve::Log},
    {"sync",     "Sync",     0.0f,   BeatSync::kSyncMax, 0.0f, "", Curve::Stepped, BeatSync::kSyncLabels},
    {"depth",    "Depth",    0.0f,   1.0f,  0.8f,  "",   Curve::Linear},
    {"delay",    "Delay",    0.5f,   10.0f, 4.0f,  "ms", Curve::Log},
    {"feedback", "Feedback", -0.95f, 0.95f, 0.5f,  "",   Curve::Linear},
    {"shape",    "Shape",    0.0f,   1.0f,  0.0f,  "",   Curve::Stepped, kShapeLabels},
};

constexpr float kMinDelayMs = 0.1f;

// Untouched up to full scale, then bends smoothly towards +-2: keeps the feedback loop bounded without
// colouring normal levels
inline float Limit(float x)
{
    float a = fabsf(x);
    if (a <= 1.0f) return x;
    return copysignf(2.0f - 1.0f / a, x);
}

}  // namespace

const ParamDesc *Flanger::Params(size_t &count) const
{
    count = sizeof(kParams) / sizeof(kParams[0]);
    return kParams;
}

void Flanger::Init(float sampleRate)
{
    sampleRate_ = sampleRate;
    line_.Clear();
    phase_ = 0.0f;
    sync_.Reset();
    glide_ = 1.0f - expf(-1.0f / (0.05f * sampleRate));
    top_ = -1.0f;  // The first Update jumps straight to its values
}

void Flanger::Update(const float *p, const Context &ctx)
{
    float ms = sampleRate_ / 1000.0f;
    sync_.Advance(ctx);
    float beats = BeatSync::Beats(p[kSync]);
    if (beats > 0.0f) {
        phase_ = sync_.StartPhase(ctx, beats);  // Locked to the beat at each block's start: the top of the sweep on the beat
        phaseInc_ = ctx.bpm / (60.0f * beats * sampleRate_);
    } else {
        phaseInc_ = p[kRate] / sampleRate_;
    }
    sine_ = lroundf(p[kShape]) == 1;
    feedback_ = p[kFeedback];
    outGain_ = 1.0f - 0.5f * fabsf(feedback_);
    topTarget_ = p[kDelay] * ms;
    bottomTarget_ = topTarget_ - p[kDepth] * (p[kDelay] - kMinDelayMs) * ms;
    if (top_ < 0.0f) { top_ = topTarget_; bottom_ = bottomTarget_; }
}

void Flanger::Process(float *buf, size_t frames)
{
    for (size_t i = 0; i < frames; i++) {
        top_ += glide_ * (topTarget_ - top_);
        bottom_ += glide_ * (bottomTarget_ - bottom_);
        // 0..1: a triangle, or a sine, both starting at the top of the sweep
        float u = sine_ ? 0.5f + 0.5f * SinCycle(phase_ + 0.25f)
                        : (phase_ < 0.5f ? 1.0f - 2.0f * phase_ : 2.0f * phase_ - 1.0f);
        float wet = line_.Read(bottom_ + (top_ - bottom_) * u);
        float dry = buf[i];
        line_.Write(Limit(dry + feedback_ * wet));
        buf[i] = outGain_ * 0.5f * (dry + wet);
        phase_ += phaseInc_;
        if (phase_ >= 1.0f) phase_ -= 1.0f;
    }
}
