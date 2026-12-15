#include "effects/mutable/MiReverb.h"

// Mutable's PC tests define this too: no hardware, no assembly
#define TEST
// Its memory is 12-bit, coarse enough to lose 5 dB of a quiet guitar: here it's float. Under a name of its own, as the
// Clouds effect has the 12-bit one
#define clouds clouds_float
#include "clouds/dsp/frame.h"
#include "clouds/dsp/fx/fx_engine.h"
#define FORMAT_12_BIT FORMAT_32_BIT
#define uint16_t float
#include "clouds/dsp/fx/reverb.h"
#undef uint16_t
#undef FORMAT_12_BIT
#undef TEST

namespace {

enum { kTime, kDiffusion, kTone };
const ParamDesc kParams[] = {
    {"time", "Time", 0.0f, 0.98f, 0.75f, "", Curve::Linear},
    {"diffusion", "Diffusion", 0.0f, 0.75f, 0.625f, "", Curve::Linear},
    {"tone", "Tone", 0.1f, 1.0f, 0.7f, "", Curve::Linear},
};

struct State {
    clouds::Reverb reverb;
    float memory[16384];
};

}  // namespace

const ParamDesc *MiReverb::Params(size_t &count) const
{
    count = sizeof(kParams) / sizeof(kParams[0]);
    return kParams;
}

void MiReverb::Init(float)
{
    State &s = state_.Renew<State>();
    s.reverb.Init(s.memory);
    s.reverb.set_amount(1.0f);  // mix does that
    s.reverb.set_input_gain(0.2f);
}

void MiReverb::Update(const float *p, const Context &)
{
    State &s = state_.As<State>();
    s.reverb.set_time(p[kTime]);
    s.reverb.set_diffusion(p[kDiffusion]);
    s.reverb.set_lp(p[kTone]);
}

void MiReverb::Process(float *buf, size_t frames)
{
    State &s = state_.As<State>();
    for (size_t i = 0; i < frames; i++) {
        clouds::FloatFrame io = {buf[i], buf[i]};
        s.reverb.Process(&io, 1);
        buf[i] = 0.5f * (io.l + io.r);
    }
}
