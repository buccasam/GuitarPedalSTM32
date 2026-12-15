#include "effects/daisysp/DsReverb.h"

#include "lib/Renew.h"

#include "daisysp-lgpl/Effects/reverbsc.cpp"

namespace {

enum { kTime, kTone };
const ParamDesc kParams[] = {
    {"time", "Time", 0.0f, 0.99f, 0.85f, "", Curve::Linear},
    {"tone", "Tone", 500.0f, 18000.0f, 8000.0f, "Hz", Curve::Log},
};

}  // namespace

const ParamDesc *DsReverb::Params(size_t &count) const
{
    count = sizeof(kParams) / sizeof(kParams[0]);
    return kParams;
}

void DsReverb::Init(float sampleRate)
{
    Renew(fx_);
    fx_.Init(sampleRate);
}

void DsReverb::Update(const float *p, const Context &)
{
    fx_.SetFeedback(p[kTime]);
    fx_.SetLpFreq(p[kTone]);
}

void DsReverb::Process(float *buf, size_t frames)
{
    for (size_t i = 0; i < frames; i++) {
        float left, right;
        fx_.Process(buf[i], buf[i], &left, &right);
        buf[i] = 0.5f * (left + right);
    }
}
