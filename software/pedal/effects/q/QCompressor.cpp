#include "effects/q/QCompressor.h"

#include <cmath>

#include "lib/dsp/FastDb.h"

namespace {

enum { kThreshold, kRatio, kKnee, kAttack, kRelease, kMakeup };
const ParamDesc kParams[] = {
    {"threshold", "Threshold", -60.0f, 0.0f, -30.0f, "dB", Curve::Linear},
    {"ratio", "Ratio", 1.0f, 20.0f, 4.0f, ":1", Curve::Log},
    {"knee", "Knee", 0.0f, 24.0f, 10.0f, "dB", Curve::Linear},
    {"attack", "Attack", 0.1f, 100.0f, 5.0f, "ms", Curve::Log},
    {"release", "Release", 10.0f, 1000.0f, 120.0f, "ms", Curve::Log},
    {"makeup", "Makeup", 0.0f, 30.0f, 6.0f, "dB", Curve::Linear},
};

}  // namespace

const ParamDesc *QCompressor::Params(size_t &count) const
{
    count = sizeof(kParams) / sizeof(kParams[0]);
    return kParams;
}

void QCompressor::Init(float sampleRate)
{
    sampleRate_ = sampleRate;
    env_ = attackMs_ = releaseMs_ = 0.0f;
}

void QCompressor::Update(const float *p, const Context &)
{
    threshold_ = p[kThreshold];
    knee_ = p[kKnee];
    lower_ = threshold_ - 0.5f * knee_;
    upper_ = threshold_ + 0.5f * knee_;
    slope_ = 1.0f - 1.0f / p[kRatio];
    makeup_ = p[kMakeup];
    if (attackMs_ != p[kAttack]) {
        attackMs_ = p[kAttack];
        attack_ = 1.0f - expf(-1000.0f / (attackMs_ * sampleRate_));
    }
    if (releaseMs_ != p[kRelease]) {
        releaseMs_ = p[kRelease];
        release_ = 1.0f - expf(-1000.0f / (releaseMs_ * sampleRate_));
    }
}

void QCompressor::Process(float *buf, size_t frames)
{
    for (size_t i = 0; i < frames; i++) {
        const float x = fabsf(buf[i]);
        env_ += (x > env_ ? attack_ : release_) * (x - env_);
        const float db = FastToDb(env_ + 1e-9f);
        float gain = 0.0f;
        if (db > upper_) {
            gain = slope_ * (threshold_ - db);
        } else if (db > lower_) {
            gain = -0.5f * slope_ * (db - lower_) * (db - lower_) / knee_;
        }
        buf[i] *= FastFromDb(gain + makeup_);
    }
}
