#include "effects/daisyseedprojects/BkDistortion.h"

#include <cmath>

namespace {

const char *const kTypeLabels[] = {"hard", "soft", "fuzz", "tube", "stages"};
enum { kHard, kSoft, kFuzz, kTube, kStages };
enum { kType, kGain, kIntensity, kTone, kLevel };
const ParamDesc kParams[] = {
    {"type", "Type", 0.0f, 4.0f, 1.0f, "", Curve::Stepped, kTypeLabels},
    {"gain", "Gain", 1.0f, 30.0f, 8.0f, "", Curve::Log},
    {"intensity", "Intensity", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"tone", "Tone", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"level", "Level", -36.0f, 6.0f, -6.0f, "dB", Curve::Linear},
};

}  // namespace

const ParamDesc *BkDistortion::Params(size_t &count) const
{
    count = sizeof(kParams) / sizeof(kParams[0]);
    return kParams;
}

void BkDistortion::Init(float sampleRate)
{
    sampleRate_ = sampleRate;
    low_ = pre_ = dc_ = 0.0f;
    tone_ = -1.0f;
    preCoeff_ = 1.0f - expf(-6.2831853f * 140.0f / sampleRate);
    post_.Set(FilterType::Lowpass, 8000.0f, 0.707f, sampleRate);
    post_.Reset();
}

void BkDistortion::Update(const float *p, const Context &)
{
    static const float kLoudness[] = {1.8f, 0.8f, 1.0f, 0.9f, 0.5f};  // Evens the types out
    const float gain = p[kGain], intensity = p[kIntensity];
    type_ = (int) lroundf(p[kType]);
    in_ = 0.5f * gain;
    switch (type_) {
    case kHard: drive_ = 1.0f - 0.95f * intensity; break;  // The ceiling
    case kSoft: drive_ = gain; break;
    case kStages: drive_ = gain * intensity + 0.5f; break;
    default: drive_ = 10.0f * intensity + 0.5f; break;
    }
    out_ = 2.0f * level_(p[kLevel]) * kLoudness[type_];
    if (tone_ != p[kTone]) {  // Its pivot moves up with it
        tone_ = p[kTone];
        toneCoeff_ = 1.0f - expf(-6.2831853f * (500.0f + 1500.0f * tone_) / sampleRate_);
    }
}

void BkDistortion::Process(float *buf, size_t frames)
{
    for (size_t i = 0; i < frames; i++) {
        pre_ += preCoeff_ * (buf[i] - pre_);
        float x = in_ * (buf[i] - pre_);
        switch (type_) {
        case kHard: x = fmaxf(-drive_, fminf(drive_, x)); break;
        case kSoft: x = tanhf(drive_ * x); break;
        case kFuzz:
            x = tanhf(drive_ * (1.0f + 0.5f * fabsf(x)) * (tanhf(drive_ * x) + 0.05f * sinf(20.0f * x)));  // Ripples: more harmonics
            break;
        case kTube: x = atanf(drive_ * x); break;
        default: x = atanf(drive_ * tanhf(drive_ * tanhf(2.0f * drive_ * x))); break;
        }
        x = post_.Process(x);
        low_ += toneCoeff_ * (x - low_);
        x = out_ * (low_ * (1.0f - tone_) + (x - low_) * tone_);
        dc_ += 0.0005f * (x - dc_);  // Clipping a lopsided wave leaves a constant level behind: take it out
        buf[i] = x - dc_;
    }
}
