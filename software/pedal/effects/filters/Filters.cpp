#include "effects/filters/Filters.h"

#include <cmath>

namespace {

const char *const kSlopeLabels[] = {"12dB", "24dB", "36dB", "48dB"};

enum { kFreq, kQ, kSlope, kGain };
const ParamDesc kLpfParams[] = {
    {"freq",  "Frequency", 20.0f,  20000.0f, 2000.0f, "Hz", Curve::Log},
    {"q",     "Q",         0.5f,   10.0f,    0.707f,  "",   Curve::Log},
    {"slope", "Slope",     0.0f,   3.0f,     0.0f,    "",   Curve::Stepped, kSlopeLabels},
    {"gain",  "Gain",      -24.0f, 24.0f,    0.0f,    "dB", Curve::Linear},
};
const ParamDesc kHpfParams[] = {
    {"freq",  "Frequency", 20.0f,  20000.0f, 200.0f, "Hz", Curve::Log},
    {"q",     "Q",         0.5f,   10.0f,    0.707f, "",   Curve::Log},
    {"slope", "Slope",     0.0f,   3.0f,     0.0f,   "",   Curve::Stepped, kSlopeLabels},
    {"gain",  "Gain",      -24.0f, 24.0f,    0.0f,   "dB", Curve::Linear},
};

enum { kBpfFreq, kBpfFreq2, kBpfQ, kBpfSlope, kBpfGain };
const ParamDesc kBpfParams[] = {
    {"freq",  "Low edge",  20.0f,  20000.0f, 300.0f,  "Hz", Curve::Log},
    {"freq2", "High edge", 20.0f,  20000.0f, 3000.0f, "Hz", Curve::Log},
    {"q",     "Q",         0.5f,   10.0f,    0.707f,  "",   Curve::Log},
    {"slope", "Slope",     0.0f,   3.0f,     0.0f,    "",   Curve::Stepped, kSlopeLabels},
    {"gain",  "Gain",      -24.0f, 24.0f,    0.0f,    "dB", Curve::Linear},
};

float DbToGain(float db)
{
    return powf(10.0f, db / 20.0f);
}

// Applies the output gain, ramping it across the block so changes don't zipper
void ApplyGain(float *buf, size_t frames, float &gain, float target)
{
    float step = (target - gain) / (float) frames;
    float g = gain;
    for (size_t i = 0; i < frames; i++) {
        g += step;
        buf[i] *= g;
    }
    gain = target;
}

}  // namespace

// ---- Lpf / Hpf ----

const ParamDesc *PassFilter::Params(size_t &count) const
{
    count = 4;
    return type_ == FilterType::Lowpass ? kLpfParams : kHpfParams;
}

void PassFilter::Init(float sampleRate)
{
    sampleRate_ = sampleRate;
    filter_.Reset();
    primed_ = false;
}

void PassFilter::Update(const float *p, const Context &)
{
    int stages = (int) lroundf(p[kSlope]) + 1;
    if (p[kFreq] != freq_ || p[kQ] != q_ || stages != stages_) {
        freq_ = p[kFreq];
        q_ = p[kQ];
        stages_ = stages;
        filter_.Set(type_, freq_, q_, stages_, sampleRate_);
    }
    gainTarget_ = DbToGain(p[kGain]);
    if (!primed_) {
        gain_ = gainTarget_;
        primed_ = true;
    }
}

void PassFilter::Process(float *buf, size_t frames)
{
    for (size_t i = 0; i < frames; i++) {
        buf[i] = filter_.Process(buf[i]);
    }
    ApplyGain(buf, frames, gain_, gainTarget_);
}

// ---- Bpf ----

const ParamDesc *Bpf::Params(size_t &count) const
{
    count = sizeof(kBpfParams) / sizeof(kBpfParams[0]);
    return kBpfParams;
}

void Bpf::Init(float sampleRate)
{
    sampleRate_ = sampleRate;
    highpass_.Reset();
    lowpass_.Reset();
    primed_ = false;
}

void Bpf::Update(const float *p, const Context &)
{
    float freq = p[kBpfFreq];
    float freq2 = p[kBpfFreq2] > freq ? p[kBpfFreq2] : freq;
    int stages = (int) lroundf(p[kBpfSlope]) + 1;
    if (freq != freq_ || freq2 != freq2_ || p[kBpfQ] != q_ || stages != stages_) {
        freq_ = freq;
        freq2_ = freq2;
        q_ = p[kBpfQ];
        stages_ = stages;
        highpass_.Set(FilterType::Highpass, freq_, q_, stages_, sampleRate_);
        lowpass_.Set(FilterType::Lowpass, freq2_, q_, stages_, sampleRate_);
    }
    gainTarget_ = DbToGain(p[kBpfGain]);
    if (!primed_) {
        gain_ = gainTarget_;
        primed_ = true;
    }
}

void Bpf::Process(float *buf, size_t frames)
{
    for (size_t i = 0; i < frames; i++) {
        buf[i] = lowpass_.Process(highpass_.Process(buf[i]));
    }
    ApplyGain(buf, frames, gain_, gainTarget_);
}
