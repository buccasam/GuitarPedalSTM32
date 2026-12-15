#include "effects/daisysp/DsCompressor.h"

#include "lib/Renew.h"

#include "daisysp-lgpl/Dynamics/compressor.cpp"

namespace {

enum { kThresh, kRatio, kAttack, kRelease, kMakeup };
const ParamDesc kParams[] = {
    {"thresh", "Threshold", -60.0f, 0.0f, -30.0f, "dB", Curve::Linear},
    {"ratio", "Ratio", 1.0f, 40.0f, 4.0f, "", Curve::Log},
    {"attack", "Attack", 1.0f, 500.0f, 10.0f, "ms", Curve::Log},
    {"release", "Release", 10.0f, 5000.0f, 150.0f, "ms", Curve::Log},
    {"makeup", "Makeup", 0.0f, 36.0f, 6.0f, "dB", Curve::Linear},
};

}  // namespace

const ParamDesc *DsCompressor::Params(size_t &count) const
{
    count = sizeof(kParams) / sizeof(kParams[0]);
    return kParams;
}

void DsCompressor::Init(float sampleRate)
{
    Renew(fx_);
    fx_.Init(sampleRate);
    fx_.AutoMakeup(false);
    for (float &v : set_) v = -1000.0f;
}

void DsCompressor::Update(const float *p, const Context &)
{
    // Its setters cost an exponential or a logarithm each: only when something moved
    for (size_t i = 0; i < sizeof(kParams) / sizeof(kParams[0]); i++) {
        if (p[i] == set_[i]) continue;
        set_[i] = p[i];
        switch (i) {
            case kThresh: fx_.SetThreshold(p[i]); break;
            case kRatio: fx_.SetRatio(p[i]); break;
            case kAttack: fx_.SetAttack(p[i] / 1000.0f); break;
            case kRelease: fx_.SetRelease(p[i] / 1000.0f); break;
            default: fx_.SetMakeup(p[i]); break;
        }
    }
}

void DsCompressor::Process(float *buf, size_t frames)
{
    for (size_t i = 0; i < frames; i++) buf[i] = fx_.Process(buf[i]);
}
