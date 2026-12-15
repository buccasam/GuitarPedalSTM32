#include "effects/q/QExpander.h"

#include <cmath>

#include "lib/dsp/FastDb.h"

namespace {

enum { kThreshold, kRatio, kAttack, kRelease, kRange };
const ParamDesc kParams[] = {
    {"threshold", "Threshold", -80.0f, -10.0f, -45.0f, "dB", Curve::Linear},
    {"ratio", "Ratio", 1.0f, 10.0f, 2.0f, "", Curve::Log},
    {"attack", "Attack", 0.1f, 50.0f, 1.0f, "ms", Curve::Log},
    {"release", "Release", 10.0f, 1000.0f, 150.0f, "ms", Curve::Log},
    {"range", "Range", 0.0f, 80.0f, 40.0f, "dB", Curve::Linear},
};

}  // namespace

const ParamDesc *QExpander::Params(size_t &count) const
{
    count = sizeof(kParams) / sizeof(kParams[0]);
    return kParams;
}

void QExpander::Init(float sampleRate)
{
    sampleRate_ = sampleRate;
    env_ = attackMs_ = releaseMs_ = 0.0f;
}

void QExpander::Update(const float *p, const Context &)
{
    threshold_ = p[kThreshold];
    slope_ = p[kRatio] - 1.0f;
    range_ = -p[kRange];
    if (attackMs_ != p[kAttack]) {
        attackMs_ = p[kAttack];
        attack_ = 1.0f - expf(-1000.0f / (attackMs_ * sampleRate_));
    }
    if (releaseMs_ != p[kRelease]) {
        releaseMs_ = p[kRelease];
        release_ = 1.0f - expf(-1000.0f / (releaseMs_ * sampleRate_));
    }
}

void QExpander::Process(float *buf, size_t frames)
{
    for (size_t i = 0; i < frames; i++) {
        const float x = fabsf(buf[i]);
        env_ += (x > env_ ? attack_ : release_) * (x - env_);
        const float db = FastToDb(env_ + 1e-9f);
        if (db < threshold_) buf[i] *= FastFromDb(fmaxf(range_, slope_ * (db - threshold_)));
    }
}
