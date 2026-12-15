#include "effects/daisysp/DsPhaser.h"

#include "lib/Renew.h"

#include <cmath>

namespace {

enum { kRate, kDepth, kFreq, kFeedback, kPoles };
const ParamDesc kParams[] = {
    {"rate", "Rate", 0.05f, 10.0f, 0.5f, "Hz", Curve::Log},
    {"depth", "Depth", 0.0f, 1.0f, 0.7f, "", Curve::Linear},
    {"freq", "Freq", 100.0f, 4000.0f, 800.0f, "Hz", Curve::Log},
    {"feedback", "Feedback", 0.0f, 0.95f, 0.3f, "", Curve::Linear},
    {"poles", "Poles", 1.0f, 8.0f, 4.0f, "", Curve::Stepped},
};

}  // namespace

const ParamDesc *DsPhaser::Params(size_t &count) const
{
    count = sizeof(kParams) / sizeof(kParams[0]);
    return kParams;
}

void DsPhaser::Init(float sampleRate)
{
    Renew(fx_);
    fx_.Init(sampleRate);
}

void DsPhaser::Update(const float *p, const Context &)
{
    fx_.SetLfoFreq(p[kRate]);
    fx_.SetLfoDepth(p[kDepth]);
    fx_.SetFreq(p[kFreq]);
    fx_.SetFeedback(p[kFeedback]);
    fx_.SetPoles((int) lroundf(p[kPoles]));
}

void DsPhaser::Process(float *buf, size_t frames)
{
    for (size_t i = 0; i < frames; i++) buf[i] = fx_.Process(buf[i]);
}
