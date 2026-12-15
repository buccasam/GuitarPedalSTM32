#include "effects/daisysp/DsWavefolder.h"

#include "lib/Renew.h"

namespace {

enum { kGain, kOffset, kLevel };
const ParamDesc kParams[] = {
    {"gain", "Gain", 1.0f, 30.0f, 6.0f, "", Curve::Log},
    {"offset", "Offset", -1.0f, 1.0f, 0.0f, "", Curve::Linear},
    {"level", "Level", -24.0f, 12.0f, -9.0f, "dB", Curve::Linear},
};

}  // namespace

const ParamDesc *DsWavefolder::Params(size_t &count) const
{
    count = sizeof(kParams) / sizeof(kParams[0]);
    return kParams;
}

void DsWavefolder::Init(float)
{
    Renew(fx_);
    fx_.Init();
    dc_ = 0.0f;
}

void DsWavefolder::Update(const float *p, const Context &)
{
    fx_.SetGain(p[kGain]);
    fx_.SetOffset(p[kOffset]);
    gain_ = level_(p[kLevel]);
}

void DsWavefolder::Process(float *buf, size_t frames)
{
    for (size_t i = 0; i < frames; i++) {
        float y = gain_ * fx_.Process(buf[i]);
        dc_ += 0.0005f * (y - dc_);  // An offset leaves a constant level behind: take it out
        buf[i] = y - dc_;
    }
}
