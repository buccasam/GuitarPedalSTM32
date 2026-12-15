#include "effects/nam/NamFull.h"

#include "effects/nam/NamFullCaptures.h"
#include "effects/nam/NamEngine.h"

namespace {

enum { kCapture, kInput, kOutput };
const ParamDesc kParams[] = {
    {"capture", "Capture", 0.0f, (float) (kNamFullCount - 1), 0.0f, "", Curve::Stepped, kNamFullLabels},
    {"input", "Input", -24.0f, 24.0f, 0.0f, "dB", Curve::Linear},
    {"output", "Output", -24.0f, 24.0f, 0.0f, "dB", Curve::Linear},
};

struct State {
    alignas(32) nam_a2full_t engine;
    nam_a2full_weights_t weights;
    nam_a2full_state_t state;
};

}  // namespace

const ParamDesc *NamFull::Params(size_t &count) const
{
    count = sizeof(kParams) / sizeof(kParams[0]);
    return kParams;
}

void NamFull::Init(float)
{
    capture_ = -1;
    Load(0);
}

void NamFull::Update(const float *p, const Context &)
{
    if ((int) p[kCapture] != capture_) Load((int) p[kCapture]);
    in_ = input_(p[kInput]);
    out_ = output_(p[kOutput]);
}

void NamFull::Process(float *buf, size_t frames)
{
    State &s = state_.As<State>();
    while (frames > 0) {
        const size_t n = frames < NAM_MAX_FRAMES ? frames : NAM_MAX_FRAMES;
        float in[NAM_MAX_FRAMES], wet[NAM_MAX_FRAMES];
        for (size_t i = 0; i < n; i++) in[i] = in_ * buf[i];
        const float *ins[] = {in};
        float *outs[] = {wet};
        nam_a2full_process(&s.engine, ins, outs, (int) n);
        for (size_t i = 0; i < n; i++) buf[i] = settle_ > 0 ? 0.0f : out_ * wet[i];
        settle_ -= settle_ > 0 ? (int) n : 0;
        buf += n;
        frames -= n;
    }
}

void NamFull::Load(int capture)
{
    State &s = state_.As<State>();
    capture_ = capture;
    nam_a2full_load_weights(&s.weights, kNamFull[capture], 12146);
    nam_a2full_init(&s.engine, &s.weights, &s.state);
    nam_a2full_reset(&s.engine);
    settle_ = NAM_A2FULL_PREWARM_SAMPLES;
}
