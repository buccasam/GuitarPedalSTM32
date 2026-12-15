#include "effects/daisysp/DsResonator.h"

#include "lib/Renew.h"

namespace {

enum { kFreq, kStructure, kBright, kDamping, kLevel };
const ParamDesc kParams[] = {
    {"freq", "Freq", 40.0f, 2000.0f, 220.0f, "Hz", Curve::Log},
    {"structure", "Structure", 0.0f, 1.0f, 0.4f, "", Curve::Linear},
    {"bright", "Brightness", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"damping", "Damping", 0.0f, 1.0f, 0.4f, "", Curve::Linear},
    {"level", "Level", -48.0f, 0.0f, -18.0f, "dB", Curve::Linear},
};

}  // namespace

const ParamDesc *DsResonator::Params(size_t &count) const
{
    count = sizeof(kParams) / sizeof(kParams[0]);
    return kParams;
}

void DsResonator::Init(float sampleRate)
{
    Renew(fx_);
    fx_.Init(0.015f, 24, sampleRate);
}

void DsResonator::Update(const float *p, const Context &)
{
    fx_.SetFreq(p[kFreq]);
    fx_.SetStructure(p[kStructure]);
    fx_.SetBrightness(p[kBright]);
    fx_.SetDamping(p[kDamping]);
    gain_ = level_(p[kLevel]);
}

void DsResonator::Process(float *buf, size_t frames)
{
    for (size_t i = 0; i < frames; i++) buf[i] = gain_ * fx_.Process(buf[i]);
}
