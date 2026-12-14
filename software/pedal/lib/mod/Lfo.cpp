#include "lib/mod/Lfo.h"

#include <cmath>

namespace {

const char *const kShapeLabels[] = {"sine", "triangle", "square", "saw-up", "saw-down", "random"};
enum { kSine, kTriangle, kSquare, kSawUp, kSawDown, kRandom };

enum { kRate, kSync, kShape };
const ParamDesc kParams[] = {
    {"rate",  "Rate",  0.02f, 20.0f, 1.0f, "Hz", Curve::Log},
    {"sync",  "Sync",  0.0f,  BeatSync::kSyncMax, 0.0f, "", Curve::Stepped, BeatSync::kSyncLabels},
    {"shape", "Shape", 0.0f,  5.0f,  0.0f, "",   Curve::Stepped, kShapeLabels},
};

constexpr float kTwoPi = 6.28318530718f;

}  // namespace

const ParamDesc *Lfo::Params(size_t &count) const
{
    count = sizeof(kParams) / sizeof(kParams[0]);
    return kParams;
}

void Lfo::Init(float)
{
    phase_ = value_ = 0.0f;
    sync_.Reset();
}

void Lfo::Update(const float *p, const Context &ctx)
{
    shape_ = (int) lroundf(p[kShape]);
    float beatsPerCycle = BeatSync::Beats(p[kSync]);
    sync_.Advance(ctx);

    float before = phase_;
    if (beatsPerCycle > 0.0f) {
        phase_ = sync_.Phase(ctx, beatsPerCycle);
    } else {
        phase_ += p[kRate] * (float) ctx.frames / ctx.sampleRate;
        phase_ -= floorf(phase_);
    }
    if (phase_ < before) {
        // New cycle: the random shape picks its next level
        seed_ = seed_ * 1664525u + 1013904223u;
        random_ = (float) (seed_ >> 8) * (2.0f / 16777216.0f) - 1.0f;
    }
    value_ = Shape(phase_);
}

float Lfo::Shape(float ph)
{
    switch (shape_) {
    case kTriangle: return ph < 0.5f ? 4.0f * ph - 1.0f : 3.0f - 4.0f * ph;
    case kSquare:   return ph < 0.5f ? 1.0f : -1.0f;
    case kSawUp:    return 2.0f * ph - 1.0f;
    case kSawDown:  return 1.0f - 2.0f * ph;
    case kRandom:   return random_;
    default:        return sinf(kTwoPi * ph);
    }
}
