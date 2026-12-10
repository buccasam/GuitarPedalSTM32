#include "effects/oscillator/Oscillator.h"

#include <cmath>

namespace {

const char *const kShapeLabels[] = {"sine", "triangle", "square", "saw"};
const uint8_t kShapeWaves[] = {
    daisysp::Oscillator::WAVE_SIN,
    daisysp::Oscillator::WAVE_POLYBLEP_TRI,
    daisysp::Oscillator::WAVE_POLYBLEP_SQUARE,
    daisysp::Oscillator::WAVE_POLYBLEP_SAW,
};

enum { kFreq, kShape, kLevel };
const ParamDesc kParams[] = {
    {"freq",  "Frequency", 0.1f, 5000.0f, 440.0f, "Hz", Curve::Log},
    {"shape", "Shape",     0.0f, 3.0f,    0.0f,   "",   Curve::Stepped, kShapeLabels},
    {"level", "Level",     0.0f, 1.0f,    1.0f,   "",   Curve::Linear},
};

}  // namespace

const ParamDesc *Oscillator::Params(size_t &count) const
{
    count = sizeof(kParams) / sizeof(kParams[0]);
    return kParams;
}

void Oscillator::Init(float sampleRate)
{
    osc_.Init(sampleRate);
    osc_.SetAmp(1.0f);
    primed_ = false;
}

void Oscillator::Update(const float *p, const Context &)
{
    osc_.SetFreq(p[kFreq]);
    osc_.SetWaveform(kShapeWaves[(int) lroundf(p[kShape])]);
    levelTarget_ = p[kLevel];
    if (!primed_) {
        level_ = levelTarget_;
        primed_ = true;
    }
}

void Oscillator::Process(float *out, size_t frames)
{
    float step = (levelTarget_ - level_) / (float) frames;
    float level = level_;
    for (size_t i = 0; i < frames; i++) {
        level += step;
        out[i] = osc_.Process() * level;
    }
    level_ = levelTarget_;
}
