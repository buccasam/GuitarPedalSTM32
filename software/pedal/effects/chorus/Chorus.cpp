#include "effects/chorus/Chorus.h"

#include <cmath>

namespace {

enum { kRate, kSync, kDepth, kDelay, kVoices };
const ParamDesc kParams[] = {
    {"rate",   "Rate",   0.05f, 5.0f,  0.8f,  "Hz", Curve::Log},
    {"sync",   "Sync",   0.0f,  BeatSync::kSyncMax, 0.0f, "", Curve::Stepped, BeatSync::kSyncLabels},
    {"depth",  "Depth",  0.0f,  1.0f,  0.5f,  "",   Curve::Linear},
    {"delay",  "Delay",  5.0f,  30.0f, 12.0f, "ms", Curve::Log},
    {"voices", "Voices", 1.0f,  3.0f,  2.0f,  "",   Curve::Stepped},
};

constexpr float kMaxSwingMs = 5.0f;

}  // namespace

const ParamDesc *Chorus::Params(size_t &count) const
{
    count = sizeof(kParams) / sizeof(kParams[0]);
    return kParams;
}

void Chorus::Init(float sampleRate)
{
    sampleRate_ = sampleRate;
    line_.Clear();
    phase_ = 0.0f;
    sync_.Reset();
    glide_ = 1.0f - expf(-1.0f / (0.05f * sampleRate));
    delay_ = swing_ = -1.0f;  // The first Update jumps straight to its values
}

void Chorus::Update(const float *p, const Context &ctx)
{
    float ms = sampleRate_ / 1000.0f;
    sync_.Advance(ctx);
    float beats = BeatSync::Beats(p[kSync]);
    if (beats > 0.0f) {
        phase_ = sync_.StartPhase(ctx, beats);  // Locked to the beat at each block's start
        phaseInc_ = ctx.bpm / (60.0f * beats * sampleRate_);
    } else {
        phaseInc_ = p[kRate] / sampleRate_;
    }
    voices_ = (int) lroundf(p[kVoices]);
    delayTarget_ = p[kDelay] * ms;
    // The swing never takes a voice below 1 ms
    swingTarget_ = p[kDepth] * fminf(kMaxSwingMs, p[kDelay] - 1.0f) * ms;
    if (delay_ < 0.0f) { delay_ = delayTarget_; swing_ = swingTarget_; }
}

void Chorus::Process(float *buf, size_t frames)
{
    const float spread = 1.0f / (float) voices_;
    const float voiceGain = 0.5f / (float) voices_;
    for (size_t i = 0; i < frames; i++) {
        delay_ += glide_ * (delayTarget_ - delay_);
        swing_ += glide_ * (swingTarget_ - swing_);
        float wet = 0.0f;
        for (int v = 0; v < voices_; v++) {
            wet += line_.Read(delay_ + swing_ * SinCycle(phase_ + v * spread));
        }
        float dry = buf[i];
        line_.Write(dry);
        buf[i] = 0.5f * dry + voiceGain * wet;
        phase_ += phaseInc_;
        if (phase_ >= 1.0f) phase_ -= 1.0f;
    }
}
