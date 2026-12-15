#include "effects/daisyseedprojects/BkGraphicEq.h"

namespace {

enum { kB100, kB200, kB400, kB800, kB1600, kB3200 };
const ParamDesc kParams[] = {
    {"b100", "100", -15.0f, 15.0f, 0.0f, "dB", Curve::Linear},
    {"b200", "200", -15.0f, 15.0f, 0.0f, "dB", Curve::Linear},
    {"b400", "400", -15.0f, 15.0f, 0.0f, "dB", Curve::Linear},
    {"b800", "800", -15.0f, 15.0f, 0.0f, "dB", Curve::Linear},
    {"b1600", "1.6k", -15.0f, 15.0f, 0.0f, "dB", Curve::Linear},
    {"b3200", "3.2k", -15.0f, 15.0f, 0.0f, "dB", Curve::Linear},
};

}  // namespace

const ParamDesc *BkGraphicEq::Params(size_t &count) const
{
    count = sizeof(kParams) / sizeof(kParams[0]);
    return kParams;
}

void BkGraphicEq::Init(float sampleRate)
{
    sampleRate_ = sampleRate;
    for (int b = 0; b < kBands; b++) {
        band_[b].Reset();
        gain_[b] = 1000.0f;  // Not set yet
    }
}

void BkGraphicEq::Update(const float *p, const Context &)
{
    static const float kFreq[kBands] = {100.0f, 200.0f, 400.0f, 800.0f, 1600.0f, 3200.0f};
    static const float kQ[kBands] = {0.7f, 0.8f, 1.1f, 1.4f, 1.6f, 1.8f};
    for (int b = kB100; b <= kB3200; b++) {
        if (gain_[b] == p[b]) continue;
        gain_[b] = p[b];
        band_[b].SetEq(EqType::Peak, kFreq[b], p[b], kQ[b], sampleRate_);
    }
}

void BkGraphicEq::Process(float *buf, size_t frames)
{
    for (size_t i = 0; i < frames; i++) {
        for (Biquad &b : band_) buf[i] = b.Process(buf[i]);
    }
}
