#include "effects/daisysp/DsString.h"

#include "lib/Renew.h"

namespace {

enum { kFreq, kBright, kDamping, kBend, kLevel };
const ParamDesc kParams[] = {
    {"freq", "Freq", 50.0f, 1000.0f, 110.0f, "Hz", Curve::Log},
    {"bright", "Brightness", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"damping", "Sustain", 0.0f, 1.0f, 0.6f, "", Curve::Linear},
    {"bend", "Bend", -1.0f, 1.0f, 0.0f, "", Curve::Linear},
    {"level", "Level", -48.0f, 0.0f, -24.0f, "dB", Curve::Linear},
};

}  // namespace

const ParamDesc *DsString::Params(size_t &count) const
{
    count = sizeof(kParams) / sizeof(kParams[0]);
    return kParams;
}

void DsString::Init(float sampleRate)
{
    Renew(fx_);
    fx_.Init(sampleRate);
}

void DsString::Update(const float *p, const Context &)
{
    fx_.SetFreq(p[kFreq]);
    fx_.SetBrightness(p[kBright]);
    fx_.SetDamping(p[kDamping]);
    fx_.SetNonLinearity(p[kBend]);
    gain_ = level_(p[kLevel]);
}

void DsString::Process(float *buf, size_t frames)
{
    for (size_t i = 0; i < frames; i++) buf[i] = gain_ * fx_.Process(buf[i]);
}
