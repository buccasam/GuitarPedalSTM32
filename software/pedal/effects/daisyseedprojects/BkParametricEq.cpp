#include "effects/daisyseedprojects/BkParametricEq.h"

namespace {

enum { kLowFreq, kLowGain, kLowQ, kMidFreq, kMidGain, kMidQ, kHighFreq, kHighGain, kHighQ };
const ParamDesc kParams[] = {
    {"lowFreq", "Low freq", 35.0f, 500.0f, 100.0f, "Hz", Curve::Log},
    {"lowGain", "Low gain", -15.0f, 15.0f, 0.0f, "dB", Curve::Linear},
    {"lowQ", "Low Q", 0.4f, 6.0f, 1.0f, "", Curve::Log},
    {"midFreq", "Mid freq", 250.0f, 5000.0f, 800.0f, "Hz", Curve::Log},
    {"midGain", "Mid gain", -15.0f, 15.0f, 0.0f, "dB", Curve::Linear},
    {"midQ", "Mid Q", 0.4f, 6.0f, 1.0f, "", Curve::Log},
    {"highFreq", "High freq", 1000.0f, 18000.0f, 4000.0f, "Hz", Curve::Log},
    {"highGain", "High gain", -15.0f, 15.0f, 0.0f, "dB", Curve::Linear},
    {"highQ", "High Q", 0.4f, 6.0f, 1.0f, "", Curve::Log},
};

}  // namespace

const ParamDesc *BkParametricEq::Params(size_t &count) const
{
    count = sizeof(kParams) / sizeof(kParams[0]);
    return kParams;
}

void BkParametricEq::Init(float sampleRate)
{
    sampleRate_ = sampleRate;
    for (Biquad &b : band_) b.Reset();
    for (float &s : set_) s = 0.0f;
}

void BkParametricEq::Update(const float *p, const Context &)
{
    static const int kFirst[] = {kLowFreq, kMidFreq, kHighFreq};
    for (int b = 0; b < 3; b++) {
        const float *want = p + kFirst[b];
        float *set = set_ + 3 * b;
        if (want[0] == set[0] && want[1] == set[1] && want[2] == set[2]) continue;
        for (int k = 0; k < 3; k++) set[k] = want[k];
        band_[b].SetEq(EqType::Peak, set[0], set[1], set[2], sampleRate_);
    }
}

void BkParametricEq::Process(float *buf, size_t frames)
{
    for (size_t i = 0; i < frames; i++) {
        for (Biquad &b : band_) buf[i] = b.Process(buf[i]);
    }
}
