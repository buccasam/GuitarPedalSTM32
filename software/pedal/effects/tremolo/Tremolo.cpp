#include "effects/tremolo/Tremolo.h"

#include <cmath>

#include "lib/dsp/SinCycle.h"

namespace {

const char *const kShapeLabels[] = {"sine", "triangle", "square"};
enum { kSine, kTriangle, kSquare };

enum { kRate, kSync, kDepth, kShape };
const ParamDesc kParams[] = {
    {"rate",  "Rate",  0.1f, 20.0f,              4.0f, "Hz", Curve::Log},
    {"sync",  "Sync",  0.0f, BeatSync::kSyncMax, 0.0f, "",   Curve::Stepped, BeatSync::kSyncLabels},
    {"depth", "Depth", 0.0f, 1.0f,               0.5f, "",   Curve::Linear},
    {"shape", "Shape", 0.0f, 2.0f,               0.0f, "",   Curve::Stepped, kShapeLabels},
};

}  // namespace

const ParamDesc *Tremolo::Params(size_t &count) const
{
    count = sizeof(kParams) / sizeof(kParams[0]);
    return kParams;
}

void Tremolo::Init(float sampleRate)
{
    sampleRate_ = sampleRate;
    phase_ = 0.0f;
    sync_.Reset();
    smoothCoeff_ = 1.0f - expf(-1.0f / (0.002f * sampleRate));
}

void Tremolo::Update(const float *p, const Context &ctx)
{
    sync_.Advance(ctx);
    float beats = BeatSync::Beats(p[kSync]);
    if (beats > 0.0f) {
        phase_ = sync_.StartPhase(ctx, beats);  // Locked to the beat at each block's start
        inc_ = ctx.bpm / (60.0f * beats * sampleRate_);
    } else {
        inc_ = p[kRate] / sampleRate_;
    }
    shape_ = (int) lroundf(p[kShape]);
    depth_ = p[kDepth];
}

void Tremolo::Process(float *buf, size_t frames)
{
    for (size_t i = 0; i < frames; i++) {
        // -1..1, at its top (full volume) when the cycle starts
        float lfo;
        switch (shape_) {
        case kTriangle: lfo = phase_ < 0.5f ? 1.0f - 4.0f * phase_ : 4.0f * phase_ - 3.0f; break;
        case kSquare:   lfo = phase_ < 0.5f ? 1.0f : -1.0f; break;
        default:        lfo = SinCycle(phase_ + 0.25f); break;  // A cosine
        }
        phase_ += inc_;
        if (phase_ >= 1.0f) phase_ -= 1.0f;
        float target = 1.0f - depth_ * (0.5f - 0.5f * lfo);  // 1 at the LFO's top, 1 - depth at its bottom
        gain_ += smoothCoeff_ * (target - gain_);
        buf[i] *= gain_;
    }
}
