#include "effects/daisyseedprojects/BkNoiseGate.h"

#include <cmath>

namespace {

enum { kThreshold, kAttack, kHold, kFade };
const ParamDesc kParams[] = {
    {"threshold", "Threshold", -80.0f, -20.0f, -55.0f, "dB", Curve::Linear},
    {"attack", "Attack", 0.1f, 20.0f, 0.5f, "ms", Curve::Log},
    {"hold", "Hold", 0.0f, 500.0f, 80.0f, "ms", Curve::Linear},
    {"fade", "Fade", 5.0f, 1000.0f, 120.0f, "ms", Curve::Log},
};

}  // namespace

const ParamDesc *BkNoiseGate::Params(size_t &count) const
{
    count = sizeof(kParams) / sizeof(kParams[0]);
    return kParams;
}

void BkNoiseGate::Init(float sampleRate)
{
    sampleRate_ = sampleRate;
    env_ = gain_ = held_ = attackMs_ = 0.0f;
    release_ = 1.0f - expf(-1.0f / (0.02f * sampleRate));
}

void BkNoiseGate::Update(const float *p, const Context &)
{
    open_ = threshold_(p[kThreshold]);
    if (attackMs_ != p[kAttack]) {
        attackMs_ = p[kAttack];
        attack_ = 1.0f - expf(-1000.0f / (attackMs_ * sampleRate_));
    }
    hold_ = 0.001f * p[kHold] * sampleRate_;
    fade_ = 1000.0f / (p[kFade] * sampleRate_);
}

void BkNoiseGate::Process(float *buf, size_t frames)
{
    for (size_t i = 0; i < frames; i++) {
        const float x = fabsf(buf[i]);
        env_ += (x > env_ ? attack_ : release_) * (x - env_);
        if (env_ > open_) {
            held_ = hold_;
            gain_ += 0.02f * (1.0f - gain_);  // Opens over a millisecond or so, without a click
        } else if (held_ > 0.0f) {
            held_ -= 1.0f;
        } else {
            gain_ = fmaxf(0.0f, gain_ - fade_);
        }
        buf[i] *= gain_;
    }
}
