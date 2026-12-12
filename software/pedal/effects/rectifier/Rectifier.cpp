#include "effects/rectifier/Rectifier.h"

#include <cmath>

namespace {

enum { kOctave, kBias, kPre, kRound, kSteep, kInvert, kFreq, kLevel };
const char *const kOnOff[] = {"off", "on"};
const char *const kOctaveLabels[] = {"up", "down"};
const ParamDesc kParams[] = {
    {"octave", "Octave",   0.0f,   1.0f,     0.0f,    "",   Curve::Stepped, kOctaveLabels},
    {"bias",  "Bias",      -1.0f,  1.0f,     0.0f,    "",   Curve::Linear},
    {"pre",   "Pre low-pass", 80.0f, 20000.0f, 400.0f, "Hz", Curve::Log},
    {"round", "Rounding",  0.0f,   1.0f,     1.0f,    "",   Curve::Stepped, kOnOff},
    {"steep", "Steepness", 2.0f,   500.0f,   100.0f,  "",   Curve::Log},
    {"invert", "Invert",   0.0f,   1.0f,     0.0f,    "",   Curve::Stepped, kOnOff},
    {"freq",  "Low-pass",  200.0f, 20000.0f, 6000.0f, "Hz", Curve::Log},
    {"level", "Output gain", -20.0f, 20.0f,  6.0f,    "dB", Curve::Linear},
};

constexpr int kLowpassStages = 2;  // 24 dB/oct
constexpr float kPreOff = 20000.0f;  // Pre low-pass at the top of its range: off
constexpr float kArm = 0.1f;         // Octave down: the wave must dip this share of the peak below zero
constexpr float kArmFloor = 1e-4f;   // ... and at least this much, so noise in silence doesn't count

}  // namespace

const ParamDesc *Rectifier::Params(size_t &count) const
{
    count = sizeof(kParams) / sizeof(kParams[0]);
    return kParams;
}

void Rectifier::Init(float sampleRate)
{
    sampleRate_ = sampleRate;
    primed_ = false;
    freq_ = -1.0f;
    lowpass_.Reset();
    pre_ = -1.0f;
    prefilter_.Reset();
    dcCoeff_ = 1.0f - 6.2831853f * 10.0f / sampleRate;
    dcX_ = dcY_ = 0.0f;
    env_ = 0.0f;
    flip_ = 1.0f;
    armed_ = false;
    fade_ = downTarget_ ? 1.0f : 0.0f;
    fadeStep_ = 1.0f / (0.05f * sampleRate);  // 50 ms
    envAttack_ = 1.0f - expf(-1.0f / (0.001f * sampleRate));  // 1 ms
    envRelease_ = expf(-1.0f / (0.2f * sampleRate));           // 200 ms
}

void Rectifier::Update(const float *p, const Context &)
{
    downTarget_ = p[kOctave] >= 0.5f;
    round_ = p[kRound] >= 0.5f;
    sign_ = p[kInvert] >= 0.5f ? -1.0f : 1.0f;
    k_ = p[kSteep];
    invK_ = 1.0f / k_;
    biasTarget_ = p[kBias];
    levelTarget_ = powf(10.0f, p[kLevel] / 20.0f);
    if (p[kPre] != pre_) {
        pre_ = p[kPre];
        prefilter_.Set(FilterType::Lowpass, pre_, 0.7071f, kLowpassStages, sampleRate_);
    }
    if (p[kFreq] != freq_) {
        freq_ = p[kFreq];
        lowpass_.Set(FilterType::Lowpass, freq_, 0.7071f, kLowpassStages, sampleRate_);
    }
    if (!primed_) {
        fade_ = downTarget_ ? 1.0f : 0.0f;
        bias_ = biasTarget_;
        level_ = levelTarget_;
        primed_ = true;
    }
}

void Rectifier::Process(float *buf, size_t frames)
{
    // Ramp bias and level across the block so knob moves don't click
    float biasStep = (biasTarget_ - bias_) / (float) frames;
    float levelStep = (levelTarget_ - level_) / (float) frames;
    float bias = bias_, level = level_;
    float x1 = dcX_, y1 = dcY_;
    bool pre = pre_ < kPreOff;
    float env = env_;
    float flip = flip_;
    bool armed = armed_;
    float fade = fade_;
    float fadeTarget = downTarget_ ? 1.0f : 0.0f;

    for (size_t i = 0; i < frames; i++) {
        bias += biasStep;
        level += levelStep;
        float x = pre ? prefilter_.Process(buf[i]) : buf[i];
        // Follow the note's peak, so the bias is a share of it whatever the playing level
        float ax = fabsf(x);
        env = ax > env ? env + envAttack_ * (ax - env) : env * envRelease_;
        float u = x + bias * env;
        float a = fabsf(u);
        float y = round_ ? a + (expf(-k_ * a) - 1.0f) * invK_ : a;

        // Octave down: up up down down. Flip the sign once per input cycle, as the wave comes up
        // through zero (where y is 0, so there's no jump), but only after it has clearly dipped below
        // zero, so small wiggles near zero don't count as a cycle. Runs in both modes, so it's in step
        // when octave down is switched on
        float arm = kArm * env;
        if (u < -(arm > kArmFloor ? arm : kArmFloor)) {
            armed = true;
        } else if (armed && u >= 0.0f) {
            flip = -flip;
            armed = false;
        }
        // Switching modes crossfades over 50 ms: octave up sits above zero on average and octave down
        // doesn't, and a sudden change of that would thump through the DC blocker
        if (fade != fadeTarget) {
            fade = fadeTarget > fade ? fminf(fade + fadeStep_, 1.0f) : fmaxf(fade - fadeStep_, 0.0f);
        }
        if (fade > 0.0f) {
            float yDown = y * flip * 0.5f;  // Down halves: the mirror image of the rounded curve. -6 dB: see Rectifier.h
            y += fade * (yDown - y);
        }
        float dc = y - x1 + dcCoeff_ * y1;  // One-pole DC blocker
        x1 = y;
        y1 = dc;
        // Invert: points the wave down instead of up. Done after the DC blocker, where the signal is
        // centred on zero, so switching it doesn't thump
        buf[i] = lowpass_.Process(dc * sign_) * level;
    }

    dcX_ = x1;
    dcY_ = y1;
    env_ = env < 1e-20f ? 0.0f : env;  // No denormals in silence
    flip_ = flip;
    armed_ = armed;
    fade_ = fade;
    bias_ = biasTarget_;
    level_ = levelTarget_;
}
