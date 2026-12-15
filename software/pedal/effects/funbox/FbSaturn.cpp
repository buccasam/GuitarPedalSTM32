#include "effects/funbox/FbSaturn.h"

#include <cmath>
#include <cstdint>
#include <cstring>

namespace {

enum { kTime, kTilt, kScatter, kFeedback, kLow, kHigh };
const ParamDesc kParams[] = {
    {"time", "Time", 20.0f, 1300.0f, 500.0f, "ms", Curve::Log},
    {"tilt", "Tilt", -1.0f, 1.0f, 0.4f, "", Curve::Linear},
    {"scatter", "Scatter", 0.0f, 1.0f, 0.1f, "", Curve::Linear},
    {"feedback", "Feedback", 0.0f, 0.95f, 0.5f, "", Curve::Linear},
    {"low", "Low", 20.0f, 5000.0f, 60.0f, "Hz", Curve::Log},
    {"high", "High", 200.0f, 12000.0f, 8000.0f, "Hz", Curve::Log},
};

}  // namespace

const ParamDesc *FbSaturn::Params(size_t &count) const
{
    count = sizeof(kParams) / sizeof(kParams[0]);
    return kParams;
}

void FbSaturn::Init(float sampleRate)
{
    sampleRate_ = sampleRate;
    stft_.Init();
    memset(re_, 0, sizeof(re_));
    memset(im_, 0, sizeof(im_));
    at_ = 0;
}

void FbSaturn::Update(const float *p, const Context &)
{
    time_ = 0.001f * p[kTime] * sampleRate_ / (float) Spectrum::kHop;
    tilt_ = p[kTilt];
    scatter_ = p[kScatter];
    feedback_ = p[kFeedback];
    const float bins = (float) kSize / sampleRate_;
    low_ = (size_t) (p[kLow] * bins);
    high_ = (size_t) (p[kHigh] * bins);
}

void FbSaturn::Process(float *buf, size_t frames)
{
    stft_.Process(buf, frames, [this](size_t bin, float &re, float &im) {
        if (bin == 1) at_ = (at_ + 1) & (kLength - 1);  // A new frame
        if (bin >= kBins || bin < low_ || bin > high_) {
            re = im = 0.0f;
            return;
        }
        const float height = sqrtf((float) bin * (1.0f / kBins));  // 0 lowest, 1 highest
        const float stray = (float) ((uint32_t) bin * 2654435761u >> 24) * (1.0f / 256.0f);  // 0..1, the same every time
        float delay = time_ * (tilt_ >= 0.0f ? 1.0f - tilt_ * (1.0f - height) : 1.0f + tilt_ * height);
        delay *= 1.0f - scatter_ * stray;
        size_t back = (size_t) delay;
        if (back < 1) back = 1;
        if (back > kLength - 1) back = kLength - 1;
        const size_t from = (at_ - back) & (kLength - 1);
        const float wetRe = re_[bin][from], wetIm = im_[bin][from];
        re_[bin][at_] = re + feedback_ * wetRe;
        im_[bin][at_] = im + feedback_ * wetIm;
        re = wetRe;
        im = wetIm;
    });
}
