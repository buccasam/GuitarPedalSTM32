#include "effects/mutable/MiPitchShifter.h"

#include <cmath>

// Mutable's PC tests define this too: no hardware, no assembly
#define TEST
#include "clouds/dsp/fx/pitch_shifter.h"
#undef TEST

namespace {

enum { kPitch, kSize };
const ParamDesc kParams[] = {
    {"pitch", "Pitch", -24.0f, 24.0f, -12.0f, "st", Curve::Linear},
    {"size", "Size", 0.0f, 1.0f, 0.8f, "", Curve::Linear},
};

struct State {
    clouds::PitchShifter shifter;
    uint16_t memory[4096];
};

}  // namespace

const ParamDesc *MiPitchShifter::Params(size_t &count) const
{
    count = sizeof(kParams) / sizeof(kParams[0]);
    return kParams;
}

void MiPitchShifter::Init(float)
{
    State &s = state_.Renew<State>();
    s.shifter.Init(s.memory);
    pitch_ = 0.0f;
    ratio_ = 1.0f;
}

void MiPitchShifter::Update(const float *p, const Context &)
{
    State &s = state_.As<State>();
    if (p[kPitch] != pitch_) {
        pitch_ = p[kPitch];
        ratio_ = exp2f(pitch_ / 12.0f);
    }
    s.shifter.set_ratio(ratio_);
    s.shifter.set_size(p[kSize]);
}

void MiPitchShifter::Process(float *buf, size_t frames)
{
    State &s = state_.As<State>();
    for (size_t i = 0; i < frames; i++) {
        clouds::FloatFrame io = {fmaxf(-1.0f, fminf(1.0f, buf[i])), 0.0f};  // Its memory is 16-bit
        s.shifter.Process(&io);
        buf[i] = io.l;
    }
}
