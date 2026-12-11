#include "lib/dsp/Mixer.h"

#include <cmath>

namespace {

const ParamDesc kGains[Mixer::kMaxChannels] = {
    {"gainA", "Gain A", -60.0f, 12.0f, 0.0f, "dB", Curve::Linear},
    {"gainB", "Gain B", -60.0f, 12.0f, 0.0f, "dB", Curve::Linear},
    {"gainC", "Gain C", -60.0f, 12.0f, 0.0f, "dB", Curve::Linear},
    {"gainD", "Gain D", -60.0f, 12.0f, 0.0f, "dB", Curve::Linear},
    {"gainE", "Gain E", -60.0f, 12.0f, 0.0f, "dB", Curve::Linear},
    {"gainF", "Gain F", -60.0f, 12.0f, 0.0f, "dB", Curve::Linear},
    {"gainG", "Gain G", -60.0f, 12.0f, 0.0f, "dB", Curve::Linear},
    {"gainH", "Gain H", -60.0f, 12.0f, 0.0f, "dB", Curve::Linear},
};
const ParamDesc kMaster = {"master", "Master", -60.0f, 12.0f, 0.0f, "dB", Curve::Linear};

float DbToGain(float db)
{
    return db <= -60.0f ? 0.0f : powf(10.0f, db / 20.0f);
}

}  // namespace

const ParamDesc *Mixer::Params(size_t &count) const
{
    // Only the channels this mixer has, then the master
    for (int c = 0; c < channels_; c++) params_[c] = kGains[c];
    params_[channels_] = kMaster;
    count = (size_t) channels_ + 1;
    return params_;
}

void Mixer::Init(float)
{
    primed_ = false;
}

void Mixer::Update(const float *p, const Context &)
{
    // The master folds into each channel's gain (at 0 dB it's exactly 1: the sum is unchanged)
    float master = DbToGain(p[channels_]);
    for (int c = 0; c < channels_; c++) target_[c] = DbToGain(p[c]) * master;
    if (!primed_) {
        for (int c = 0; c < channels_; c++) gain_[c] = target_[c];
        primed_ = true;
    }
}

void Mixer::Process(const float *const *in, float *out, size_t frames)
{
    if (frames == 0) return;
    // The connected channels, with their gain ramps
    const float *src[kMaxChannels];
    float g[kMaxChannels], step[kMaxChannels];
    int n = 0;
    for (int c = 0; c < channels_; c++) {
        if (!in[c]) continue;
        src[n] = in[c];
        g[n] = gain_[c];
        step[n] = (target_[c] - gain_[c]) / (float) frames;
        n++;
    }
    for (int c = 0; c < channels_; c++) gain_[c] = target_[c];

    // Every input is read at i before out[i] is written, so out may be one of them
    for (size_t i = 0; i < frames; i++) {
        float sum = 0.0f;
        for (int k = 0; k < n; k++) {
            g[k] += step[k];
            sum += src[k][i] * g[k];
        }
        out[i] = sum;
    }
}
