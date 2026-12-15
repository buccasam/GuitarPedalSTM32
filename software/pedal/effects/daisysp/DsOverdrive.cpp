#include "effects/daisysp/DsOverdrive.h"

#include "lib/Renew.h"

namespace {

enum { kDrive, kLevel };
const ParamDesc kParams[] = {
    {"drive", "Drive", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"level", "Level", -36.0f, 6.0f, -14.0f, "dB", Curve::Linear},
};

}  // namespace

const ParamDesc *DsOverdrive::Params(size_t &count) const
{
    count = sizeof(kParams) / sizeof(kParams[0]);
    return kParams;
}

void DsOverdrive::Init(float)
{
    Renew(fx_);
    fx_.Init();
}

void DsOverdrive::Update(const float *p, const Context &)
{
    fx_.SetDrive(p[kDrive]);
    gain_ = level_(p[kLevel]);
}

void DsOverdrive::Process(float *buf, size_t frames)
{
    for (size_t i = 0; i < frames; i++) buf[i] = gain_ * fx_.Process(buf[i]);
}
