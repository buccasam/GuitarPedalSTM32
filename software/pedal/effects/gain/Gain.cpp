#include "effects/gain/Gain.h"

#include <cmath>

namespace {

enum { kGain };
const ParamDesc kParams[] = {
    {"gain", "Gain", -60.0f, 24.0f, 0.0f, "dB", Curve::Linear},
};

}  // namespace

const ParamDesc *Gain::Params(size_t &count) const
{
    count = sizeof(kParams) / sizeof(kParams[0]);
    return kParams;
}

void Gain::Init(float)
{
    primed_ = false;
}

void Gain::Update(const float *p, const Context &)
{
    target_ = p[kGain] <= -60.0f ? 0.0f : powf(10.0f, p[kGain] / 20.0f);
    if (!primed_) {
        gain_ = target_;
        primed_ = true;
    }
}

void Gain::Process(float *buf, size_t frames)
{
    if (frames == 0) return;
    float g = gain_;
    float step = (target_ - gain_) / (float) frames;
    for (size_t i = 0; i < frames; i++) {
        g += step;
        buf[i] *= g;
    }
    gain_ = target_;
}
