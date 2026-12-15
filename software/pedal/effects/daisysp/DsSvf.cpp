#include "effects/daisysp/DsSvf.h"

#include "lib/Renew.h"

#include <cmath>

namespace {

const char *const kModeLabels[] = {"low", "high", "band", "notch", "peak"};
enum { kMode, kFreq, kRes, kDrive };
const ParamDesc kParams[] = {
    {"mode", "Mode", 0.0f, 4.0f, 0.0f, "", Curve::Stepped, kModeLabels},
    {"freq", "Freq", 20.0f, 15000.0f, 1000.0f, "Hz", Curve::Log},
    {"res", "Resonance", 0.0f, 0.95f, 0.3f, "", Curve::Linear},
    {"drive", "Drive", 0.0f, 10.0f, 0.0f, "", Curve::Linear},
};

}  // namespace

const ParamDesc *DsSvf::Params(size_t &count) const
{
    count = sizeof(kParams) / sizeof(kParams[0]);
    return kParams;
}

void DsSvf::Init(float sampleRate)
{
    Renew(fx_);
    fx_.Init(sampleRate);
}

void DsSvf::Update(const float *p, const Context &)
{
    mode_ = (int) lroundf(p[kMode]);
    fx_.SetDrive(p[kDrive]);
    fx_.SetRes(p[kRes]);
    fx_.SetFreq(p[kFreq]);
}

void DsSvf::Process(float *buf, size_t frames)
{
    for (size_t i = 0; i < frames; i++) {
        fx_.Process(buf[i]);
        switch (mode_) {
            case 0: buf[i] = fx_.Low(); break;
            case 1: buf[i] = fx_.High(); break;
            case 2: buf[i] = fx_.Band(); break;
            case 3: buf[i] = fx_.Notch(); break;
            default: buf[i] = fx_.Peak(); break;
        }
    }
}
