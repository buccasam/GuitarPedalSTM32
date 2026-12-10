#include "effects/tremolo/Tremolo.h"

#include <cmath>

namespace {

const char *const kShapeLabels[] = {"sine", "triangle", "square"};
const uint8_t kShapeWaves[] = {
    daisysp::Oscillator::WAVE_SIN,
    daisysp::Oscillator::WAVE_TRI,
    daisysp::Oscillator::WAVE_SQUARE,
};

enum { kRate, kDepth, kShape };
const ParamDesc kParams[] = {
    {"rate",  "Rate",  0.1f, 20.0f, 4.0f, "Hz", Curve::Log},
    {"depth", "Depth", 0.0f, 1.0f,  0.5f, "",   Curve::Linear},
    {"shape", "Shape", 0.0f, 2.0f,  0.0f, "",   Curve::Stepped, kShapeLabels},
};

}  // namespace

const ParamDesc *Tremolo::Params(size_t &count) const
{
    count = sizeof(kParams) / sizeof(kParams[0]);
    return kParams;
}

void Tremolo::Init(float sampleRate)
{
    lfo_.Init(sampleRate);
    lfo_.SetAmp(1.0f);
    smoothCoeff_ = 1.0f - expf(-1.0f / (0.002f * sampleRate));
}

void Tremolo::Update(const float *p, const Context &)
{
    lfo_.SetFreq(p[kRate]);
    lfo_.SetWaveform(kShapeWaves[(int) lroundf(p[kShape])]);
    depth_ = p[kDepth];
}

void Tremolo::Process(float *buf, size_t frames)
{
    for (size_t i = 0; i < frames; i++) {
        float lfo = lfo_.Process();                         // -1..1
        float target = 1.0f - depth_ * (0.5f - 0.5f * lfo);  // 1 at the LFO's top, 1 - depth at its bottom
        gain_ += smoothCoeff_ * (target - gain_);
        buf[i] *= gain_;
    }
}
