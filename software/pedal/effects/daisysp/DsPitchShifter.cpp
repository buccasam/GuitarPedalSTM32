#include "effects/daisysp/DsPitchShifter.h"

#include "lib/Renew.h"

namespace {

enum { kPitch, kSize, kFun };
const ParamDesc kParams[] = {
    {"pitch", "Pitch", 0.0f, 23.0f, 12.0f, "st", Curve::Stepped},
    {"size", "Size", 20.0f, 340.0f, 80.0f, "ms", Curve::Log},
    {"fun", "Fun", 0.0f, 1.0f, 0.0f, "", Curve::Linear},
};

}  // namespace

const ParamDesc *DsPitchShifter::Params(size_t &count) const
{
    count = sizeof(kParams) / sizeof(kParams[0]);
    return kParams;
}

void DsPitchShifter::Init(float sampleRate)
{
    Renew(fx_);
    fx_.Init(sampleRate);
    sampleRate_ = sampleRate;
    size_ = 0.0f;
}

void DsPitchShifter::Update(const float *p, const Context &)
{
    const float size = p[kSize] * sampleRate_ / 1000.0f;
    if (size != size_) {
        size_ = size;
        fx_.SetDelSize((uint32_t) size);
    }
    fx_.SetTransposition(p[kPitch]);
    fx_.SetFun(p[kFun]);
}

void DsPitchShifter::Process(float *buf, size_t frames)
{
    for (size_t i = 0; i < frames; i++) buf[i] = fx_.Process(buf[i]);
}
