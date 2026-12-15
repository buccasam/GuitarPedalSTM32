#include "effects/daisysp/DsDecimator.h"

#include "lib/Renew.h"

namespace {

const char *const kSmoothLabels[] = {"off", "on"};
enum { kRate, kCrush, kSmooth };
const ParamDesc kParams[] = {
    {"rate", "Rate", 0.0f, 1.0f, 0.4f, "", Curve::Linear},
    {"crush", "Crush", 0.0f, 1.0f, 0.4f, "", Curve::Linear},
    {"smooth", "Smooth", 0.0f, 1.0f, 0.0f, "", Curve::Stepped, kSmoothLabels},
};

}  // namespace

const ParamDesc *DsDecimator::Params(size_t &count) const
{
    count = sizeof(kParams) / sizeof(kParams[0]);
    return kParams;
}

void DsDecimator::Init(float)
{
    Renew(fx_);
    fx_.Init();
}

void DsDecimator::Update(const float *p, const Context &)
{
    fx_.SetDownsampleFactor(p[kRate]);
    fx_.SetBitcrushFactor(p[kCrush]);
    fx_.SetSmoothCrushing(p[kSmooth] >= 0.5f);
}

void DsDecimator::Process(float *buf, size_t frames)
{
    for (size_t i = 0; i < frames; i++) buf[i] = fx_.Process(buf[i]);
}
