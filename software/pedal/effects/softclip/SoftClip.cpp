#include "effects/softclip/SoftClip.h"

#include <cmath>

namespace {

enum { kDrive, kHardness, kLevel };
const ParamDesc kParams[] = {
    {"drive",    "Input gain",  0.0f,   40.0f, 12.0f, "dB", Curve::Linear},
    {"hardness", "Hardness",    1.0f,   10.0f, 2.75f, "",   Curve::Log},
    {"level",    "Output gain", -40.0f, 6.0f,  -6.0f, "dB", Curve::Linear},
};

float DbToGain(float db)
{
    return powf(10.0f, db / 20.0f);
}

}  // namespace

const ParamDesc *SoftClip::Params(size_t &count) const
{
    count = sizeof(kParams) / sizeof(kParams[0]);
    return kParams;
}

void SoftClip::Init(float)
{
    primed_ = false;
}

void SoftClip::Update(const float *p, const Context &)
{
    driveTarget_ = DbToGain(p[kDrive]);
    levelTarget_ = DbToGain(p[kLevel]);
    k_ = p[kHardness];
    invK_ = 1.0f / k_;
    if (!primed_) {
        drive_ = driveTarget_;
        level_ = levelTarget_;
        primed_ = true;
    }
}

void SoftClip::Process(float *buf, size_t frames)
{
    // Ramp the gains across the block so knob moves don't zipper
    float driveStep = (driveTarget_ - drive_) / (float) frames;
    float levelStep = (levelTarget_ - level_) / (float) frames;
    float drive = drive_, level = level_;

    for (size_t i = 0; i < frames; i++) {
        drive += driveStep;
        level += levelStep;
        float x = buf[i] * drive;
        float ax = fabsf(x);
        float y;
        if (k_ == 1.0f) {
            y = x / (1.0f + ax);
        } else if (k_ == 2.0f) {
            y = x / sqrtf(1.0f + x * x);
        } else {
            y = x / powf(1.0f + powf(ax, k_), invK_);
        }
        buf[i] = y * level;
    }

    drive_ = driveTarget_;
    level_ = levelTarget_;
}
