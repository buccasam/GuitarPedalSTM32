#include "effects/daisysp/DsLimiter.h"

#include "lib/Renew.h"

namespace {

enum { kGain };
const ParamDesc kParams[] = {
    {"gain", "Gain", 0.0f, 36.0f, 12.0f, "dB", Curve::Linear},
};

}  // namespace

const ParamDesc *DsLimiter::Params(size_t &count) const
{
    count = sizeof(kParams) / sizeof(kParams[0]);
    return kParams;
}

void DsLimiter::Init(float)
{
    Renew(fx_);
    fx_.Init();
}

void DsLimiter::Update(const float *p, const Context &)
{
    gain_ = db_(p[kGain]);
}

void DsLimiter::Process(float *buf, size_t frames)
{
    fx_.ProcessBlock(buf, frames, gain_);
}
