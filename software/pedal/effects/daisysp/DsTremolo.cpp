#include "effects/daisysp/DsTremolo.h"

#include "lib/Renew.h"

#include <cmath>

namespace {

const char *const kShapeLabels[] = {"sine", "triangle", "saw", "ramp", "square"};
enum { kRate, kDepth, kShape };
const ParamDesc kParams[] = {
    {"rate", "Rate", 0.1f, 20.0f, 5.0f, "Hz", Curve::Log},
    {"depth", "Depth", 0.0f, 1.0f, 0.7f, "", Curve::Linear},
    {"shape", "Shape", 0.0f, 4.0f, 0.0f, "", Curve::Stepped, kShapeLabels},
};

}  // namespace

const ParamDesc *DsTremolo::Params(size_t &count) const
{
    count = sizeof(kParams) / sizeof(kParams[0]);
    return kParams;
}

void DsTremolo::Init(float sampleRate)
{
    Renew(fx_);
    fx_.Init(sampleRate);
}

void DsTremolo::Update(const float *p, const Context &)
{
    fx_.SetFreq(p[kRate]);
    fx_.SetDepth(p[kDepth]);
    fx_.SetWaveform((int) lroundf(p[kShape]));  // In daisysp::Oscillator's order
}

void DsTremolo::Process(float *buf, size_t frames)
{
    for (size_t i = 0; i < frames; i++) buf[i] = fx_.Process(buf[i]);
}
