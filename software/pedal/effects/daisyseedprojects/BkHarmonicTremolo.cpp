#include "effects/daisyseedprojects/BkHarmonicTremolo.h"

#include <cmath>

#include "lib/dsp/SinCycle.h"

namespace {

enum { kRate, kSync, kDepth };
const ParamDesc kParams[] = {
    {"rate", "Rate", 0.2f, 16.0f, 4.0f, "Hz", Curve::Log},
    {"sync", "Sync", 0.0f, BeatSync::kSyncMax, 0.0f, "", Curve::Stepped, BeatSync::kSyncLabels},
    {"depth", "Depth", 0.0f, 1.0f, 0.6f, "", Curve::Linear},
};

}  // namespace

const ParamDesc *BkHarmonicTremolo::Params(size_t &count) const
{
    count = sizeof(kParams) / sizeof(kParams[0]);
    return kParams;
}

void BkHarmonicTremolo::Init(float sampleRate)
{
    sampleRate_ = sampleRate;
    sync_.Reset();
    phase_ = depth_ = low_ = high_ = 0.0f;
    lowCoeff_ = 1.0f - expf(-6.2831853f * 144.0f / sampleRate);
    highCoeff_ = 1.0f - expf(-6.2831853f * 636.0f / sampleRate);
    eq_[0].Set(FilterType::Highpass, 63.0f, 0.707f, sampleRate);
    eq_[1].Set(FilterType::Lowpass, 11200.0f, 0.707f, sampleRate);
    eq_[2].SetEq(EqType::LowShelf, 37.0f, -10.5f, 1.0f, sampleRate);
    eq_[3].SetEq(EqType::Peak, 254.0f, 2.0f, 0.707f, sampleRate);
    eq_[4].SetEq(EqType::Peak, 7500.0f, -3.37f, 0.263f, sampleRate);
    for (Biquad &b : eq_) b.Reset();
}

void BkHarmonicTremolo::Update(const float *p, const Context &ctx)
{
    sync_.Advance(ctx);
    const float beats = BeatSync::Beats(p[kSync]);
    if (beats > 0.0f) {
        phase_ = sync_.StartPhase(ctx, beats);
        inc_ = ctx.bpm / (60.0f * beats * sampleRate_);
    } else {
        inc_ = p[kRate] / sampleRate_;
    }
    depthTarget_ = 1.25f * p[kDepth];
}

void BkHarmonicTremolo::Process(float *buf, size_t frames)
{
    depth_ += 0.1f * (depthTarget_ - depth_);
    const float makeup = 1.2f / sqrtf(1.0f + 0.5f * depth_ * depth_);  // Swinging is louder than standing still
    for (size_t i = 0; i < frames; i++) {
        const float lfo = depth_ * SinCycle(phase_);
        phase_ += inc_;
        if (phase_ >= 1.0f) phase_ -= 1.0f;
        low_ += lowCoeff_ * (buf[i] - low_);
        high_ += highCoeff_ * (buf[i] - high_);
        float y = low_ * (1.0f + lfo) + (buf[i] - high_) * (1.0f - lfo);
        for (Biquad &b : eq_) y = b.Process(y);
        buf[i] = makeup * y;
    }
}
