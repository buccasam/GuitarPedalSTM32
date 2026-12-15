#include "effects/daisysp/DsAutowah.h"

#include "lib/Renew.h"

namespace {

enum { kWah, kLevel };
const ParamDesc kParams[] = {
    {"wah", "Wah", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
    {"level", "Level", 0.0f, 1.0f, 0.7f, "", Curve::Linear},
};

}  // namespace

const ParamDesc *DsAutowah::Params(size_t &count) const
{
    count = sizeof(kParams) / sizeof(kParams[0]);
    return kParams;
}

void DsAutowah::Init(float sampleRate)
{
    Renew(fx_);
    fx_.Init(sampleRate);
}

void DsAutowah::Update(const float *p, const Context &)
{
    fx_.SetWah(p[kWah]);
    fx_.SetLevel(p[kLevel]);
    fx_.SetDryWet(100.0f);  // mix does that
}

void DsAutowah::Process(float *buf, size_t frames)
{
    for (size_t i = 0; i < frames; i++) buf[i] = fx_.Process(buf[i]);
}
