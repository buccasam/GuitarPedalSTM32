#include "effects/mutable/MiEnsemble.h"

#include <cmath>

// Mutable's PC tests define this too: no hardware, no assembly
#define TEST
#include "rings/dsp/fx/ensemble.h"
#include "rings/resources.cc"
#undef TEST

namespace {

enum { kAmount, kDepth };
const ParamDesc kParams[] = {
    {"amount", "Amount", 0.0f, 1.0f, 0.9f, "", Curve::Linear},
    {"depth", "Depth", 0.0f, 1.0f, 0.6f, "", Curve::Linear},
};

struct State {
    rings::Ensemble ensemble;
    uint16_t memory[4096];
};

}  // namespace

const ParamDesc *MiEnsemble::Params(size_t &count) const
{
    count = sizeof(kParams) / sizeof(kParams[0]);
    return kParams;
}

void MiEnsemble::Init(float)
{
    State &s = state_.Renew<State>();
    s.ensemble.Init(s.memory);
}

void MiEnsemble::Update(const float *p, const Context &)
{
    State &s = state_.As<State>();
    s.ensemble.set_amount(p[kAmount]);
    s.ensemble.set_depth(p[kDepth]);
}

void MiEnsemble::Process(float *buf, size_t frames)
{
    State &s = state_.As<State>();
    float right[kMaxBlockFrames];
    for (size_t i = 0; i < frames; i++) right[i] = buf[i] = fmaxf(-1.0f, fminf(1.0f, buf[i]));  // Its memory is 16-bit
    s.ensemble.Process(buf, right, frames);
}
