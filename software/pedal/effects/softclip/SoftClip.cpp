#include "effects/softclip/SoftClip.h"

#include <cmath>

namespace {

enum { kDrive, kBias, kHardness, kLevel };
const ParamDesc kParams[] = {
    {"drive",    "Input gain",  0.0f,   40.0f, 12.0f, "dB", Curve::Linear},
    {"bias",     "Bias",        -1.0f,  1.0f,  0.0f,  "",   Curve::Linear},
    {"hardness", "Hardness",    1.0f,   10.0f, 2.75f, "",   Curve::Log},
    {"level",    "Output gain", -40.0f, 6.0f,  -6.0f, "dB", Curve::Linear},
};

float DbToGain(float db)
{
    return powf(10.0f, db / 20.0f);
}

// The curve: y = x / (1 + |x|^k)^(1/k), with cheaper forms for k = 1 and 2
inline float Shape(float x, float k, float invK)
{
    float ax = fabsf(x);
    if (k == 1.0f) return x / (1.0f + ax);
    if (k == 2.0f) return x / sqrtf(1.0f + x * x);
    return x / powf(1.0f + powf(ax, k), invK);
}

}  // namespace

const ParamDesc *SoftClip::Params(size_t &count) const
{
    count = sizeof(kParams) / sizeof(kParams[0]);
    return kParams;
}

void SoftClip::Init(float sampleRate)
{
    primed_ = false;
    dcCoeff_ = 1.0f - 6.2831853f * 10.0f / sampleRate;
    dcX_ = dcY_ = 0.0f;
    dcOn_ = false;
}

void SoftClip::Update(const float *p, const Context &)
{
    driveTarget_ = DbToGain(p[kDrive]);
    levelTarget_ = DbToGain(p[kLevel]);
    k_ = p[kHardness];
    invK_ = 1.0f / k_;
    biasTarget_ = p[kBias];
    offTarget_ = biasTarget_ == 0.0f ? 0.0f : Shape(biasTarget_, k_, invK_);
    if (!primed_) {
        drive_ = driveTarget_;
        level_ = levelTarget_;
        bias_ = biasTarget_;
        off_ = offTarget_;
        primed_ = true;
    }
}

void SoftClip::Process(float *buf, size_t frames)
{
    // Ramp the gains across the block so knob moves don't zipper
    float driveStep = (driveTarget_ - drive_) / (float) frames;
    float levelStep = (levelTarget_ - level_) / (float) frames;
    float drive = drive_, level = level_;

    if (bias_ != 0.0f || biasTarget_ != 0.0f) dcOn_ = true;
    if (!dcOn_) {
        // Symmetric: the plain curve
        for (size_t i = 0; i < frames; i++) {
            drive += driveStep;
            level += levelStep;
            buf[i] = Shape(buf[i] * drive, k_, invK_) * level;
        }
    } else {
        float biasStep = (biasTarget_ - bias_) / (float) frames;
        float offStep = (offTarget_ - off_) / (float) frames;
        float bias = bias_, off = off_;
        float x1 = dcX_, y1 = dcY_;
        for (size_t i = 0; i < frames; i++) {
            drive += driveStep;
            level += levelStep;
            bias += biasStep;
            off += offStep;
            float y = Shape(buf[i] * drive + bias, k_, invK_) - off;
            float dc = y - x1 + dcCoeff_ * y1;  // One-pole DC blocker
            x1 = y;
            y1 = dc;
            buf[i] = dc * level;
        }
        dcX_ = x1;
        dcY_ = y1;
        // Back at bias 0, and what the blocker still takes off is below -80 dB: back to the plain curve
        if (biasTarget_ == 0.0f && fabsf(y1 - x1) < 1e-4f) {
            dcOn_ = false;
            dcX_ = dcY_ = 0.0f;
        }
    }

    drive_ = driveTarget_;
    level_ = levelTarget_;
    bias_ = biasTarget_;
    off_ = offTarget_;
}
