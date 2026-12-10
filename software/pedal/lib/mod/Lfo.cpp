#include "lib/mod/Lfo.h"

#include <cmath>

namespace {

const char *const kSyncLabels[] = {"off", "4/1", "2/1", "1/1", "1/2", "1/4", "1/4T", "1/8", "1/8T", "1/16"};
// Beats (quarter notes) per cycle for each sync setting; 0 = off
const float kSyncBeats[] = {0.0f, 16.0f, 8.0f, 4.0f, 2.0f, 1.0f, 2.0f / 3.0f, 0.5f, 1.0f / 3.0f, 0.25f};

const char *const kShapeLabels[] = {"sine", "triangle", "square", "saw up", "saw down", "random"};
enum { kSine, kTriangle, kSquare, kSawUp, kSawDown, kRandom };

enum { kRate, kSync, kShape };
const ParamDesc kParams[] = {
    {"rate",  "Rate",  0.02f, 20.0f, 1.0f, "Hz", Curve::Log},
    {"sync",  "Sync",  0.0f,  9.0f,  0.0f, "",   Curve::Stepped, kSyncLabels},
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
    phase_ = beats_ = lastBeatPhase_ = value_ = 0.0f;
}

void Lfo::Update(const float *p, const Context &ctx)
{
    shape_ = (int) lroundf(p[kShape]);
    float beatsPerCycle = kSyncBeats[(int) lroundf(p[kSync])];

    // Count whole beats, so cycles longer than one beat stay in step with the tempo
    if (ctx.beatPhase < lastBeatPhase_) beats_ += 1.0f;
    lastBeatPhase_ = ctx.beatPhase;

    float before = phase_;
    if (beatsPerCycle > 0.0f) {
        // 48 beats is a whole number of cycles of every length (16 beats down to 1/3), so wrapping the
        // count there keeps the phase continuous and the float precise
        if (beats_ >= 48.0f) beats_ -= 48.0f;
        phase_ = fmodf((beats_ + ctx.beatPhase) / beatsPerCycle, 1.0f);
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
