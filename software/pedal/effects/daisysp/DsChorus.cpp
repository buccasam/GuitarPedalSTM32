#include "effects/daisysp/DsChorus.h"

#include "lib/Renew.h"

namespace {

enum { kRate, kDepth, kDelay, kFeedback };
const ParamDesc kParams[] = {
    {"rate", "Rate", 0.05f, 5.0f, 0.4f, "Hz", Curve::Log},
    {"depth", "Depth", 0.0f, 1.0f, 0.7f, "", Curve::Linear},
    {"delay", "Delay", 1.0f, 50.0f, 10.0f, "ms", Curve::Log},
    {"feedback", "Feedback", 0.0f, 0.95f, 0.2f, "", Curve::Linear},
};

}  // namespace

const ParamDesc *DsChorus::Params(size_t &count) const
{
    count = sizeof(kParams) / sizeof(kParams[0]);
    return kParams;
}

void DsChorus::Init(float sampleRate)
{
    Renew(fx_);
    fx_.Init(sampleRate);
}

void DsChorus::Update(const float *p, const Context &)
{
    fx_.SetLfoFreq(p[kRate]);
    fx_.SetLfoDepth(p[kDepth]);
    fx_.SetDelayMs(p[kDelay]);
    fx_.SetFeedback(p[kFeedback]);
}

void DsChorus::Process(float *buf, size_t frames)
{
    for (size_t i = 0; i < frames; i++) buf[i] = fx_.Process(buf[i]);
}
