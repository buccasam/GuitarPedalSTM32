#include "lib/dsp/Mixer.h"

#include <cmath>

namespace {

enum { kGainA, kGainB };
const ParamDesc kParams[] = {
    {"gainA", "Gain A", -60.0f, 12.0f, 0.0f, "dB", Curve::Linear},
    {"gainB", "Gain B", -60.0f, 12.0f, 0.0f, "dB", Curve::Linear},
};

float DbToGain(float db)
{
    return db <= -60.0f ? 0.0f : powf(10.0f, db / 20.0f);
}

}  // namespace

const ParamDesc *Mixer::Params(size_t &count) const
{
    count = sizeof(kParams) / sizeof(kParams[0]);
    return kParams;
}

void Mixer::Init(float)
{
    primed_ = false;
}

void Mixer::Update(const float *p, const Context &)
{
    targetA_ = DbToGain(p[kGainA]);
    targetB_ = DbToGain(p[kGainB]);
    if (!primed_) {
        gainA_ = targetA_;
        gainB_ = targetB_;
        primed_ = true;
    }
}

void Mixer::Process(const float *a, const float *b, float *out, size_t frames)
{
    if (frames == 0) return;
    float stepA = (targetA_ - gainA_) / (float) frames;
    float stepB = (targetB_ - gainB_) / (float) frames;
    float ga = gainA_, gb = gainB_;
    for (size_t i = 0; i < frames; i++) {
        ga += stepA;
        gb += stepB;
        out[i] = a[i] * ga + b[i] * gb;
    }
    gainA_ = targetA_;
    gainB_ = targetB_;
}
