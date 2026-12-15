#include "effects/cloudseed/CloudSeed.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

// What the engine expects its plugin to define
#define BUFFER_SIZE 64
#define MAX_STR_SIZE 32
#ifndef _WIN32
#define strcpy_s(to, size, from) snprintf(to, size, "%s", from)
#endif
#ifdef __arm__  // newlib only has these outside std
namespace std { using ::sinf; using ::sqrtf; using ::expf; }
#endif
#include "cloudseed/DSP/ReverbController.h"
#include "cloudseed/DSP/Biquad.cpp"
#include "cloudseed/DSP/RandomBuffer.cpp"
#include "cloudseed/Parameters.cpp"

namespace {

namespace Parameter = Cloudseed::Parameter;

const char *const kEarlyLabels[] = {"off", "on"};
enum { kTime, kSize, kPredelay, kLines, kDiffusion, kEarly, kMod, kRate, kLowcut, kHighcut, kLevel };
const ParamDesc kParams[] = {
    {"time", "Time", 0.0f, 1.0f, 0.63f, "", Curve::Linear},
    {"size", "Size", 0.0f, 1.0f, 0.47f, "", Curve::Linear},
    {"predelay", "Predelay", 0.0f, 1.0f, 0.0f, "", Curve::Linear},
    {"lines", "Lines", 1.0f, 12.0f, 8.0f, "", Curve::Stepped},
    {"diffusion", "Diffusion", 0.0f, 1.0f, 0.85f, "", Curve::Linear},
    {"early", "Early", 0.0f, 1.0f, 0.0f, "", Curve::Stepped, kEarlyLabels},
    {"mod", "Mod", 0.0f, 1.0f, 0.27f, "", Curve::Linear},
    {"rate", "Rate", 0.0f, 1.0f, 0.23f, "", Curve::Linear},
    {"lowcut", "Low Cut", 0.0f, 1.0f, 0.3f, "", Curve::Linear},
    {"highcut", "High Cut", 0.0f, 1.0f, 0.6f, "", Curve::Linear},
    {"level", "Level", 0.0f, 1.0f, 0.8f, "", Curve::Linear},
};

// The rest, as in its "Dark Plate" program
const struct { int id; float value; } kFixed[] = {
    {Parameter::Interpolation, 1.0f},        {Parameter::LowCutEnabled, 1.0f},        {Parameter::HighCutEnabled, 1.0f},
    {Parameter::EarlyDiffuseCount, 0.3f},    {Parameter::EarlyDiffuseDelay, 0.31f},   {Parameter::EarlyDiffuseFeedback, 0.77f},
    {Parameter::EarlyDiffuseModAmount, 0.14f}, {Parameter::EarlyDiffuseModRate, 0.25f}, {Parameter::LateMode, 1.0f},
    {Parameter::LateDiffuseEnabled, 1.0f},   {Parameter::LateDiffuseCount, 0.49f},    {Parameter::LateDiffuseDelay, 0.24f},
    {Parameter::EqHighShelfEnabled, 1.0f},   {Parameter::EqHighFreq, 0.51f},          {Parameter::EqHighGain, 0.77f},
    {Parameter::EqCutoff, 0.98f},            {Parameter::EqLowFreq, 0.39f},           {Parameter::EqLowGain, 0.56f},
    {Parameter::SeedTap, 0.33f},             {Parameter::SeedDiffusion, 0.19f},       {Parameter::SeedDelay, 0.22f},
    {Parameter::SeedPostDiffusion, 0.37f},   {Parameter::TapDecay, 1.0f},             {Parameter::TapLength, 0.99f},
    {Parameter::TapCount, 0.2f},
};

struct State {
    Cloudseed::ReverbController reverb{48000};
};

}  // namespace

const ParamDesc *CloudSeed::Params(size_t &count) const
{
    count = sizeof(kParams) / sizeof(kParams[0]);
    return kParams;
}

void CloudSeed::Init(float sampleRate)
{
    srand(1);  // It takes its delay lines' starting phases from rand()
    if (made_) state_.As<State>().~State();  // It keeps its random numbers in std::vectors
    state_.Renew<State>();
    made_ = true;
    Cloudseed::ReverbController &reverb = state_.As<State>().reverb;
    reverb.SetSamplerate((int) sampleRate);
    for (int i = 0; i < Parameter::COUNT; i++) reverb.SetParameter(i, 0.0);
    for (const auto &[id, value] : kFixed) reverb.SetParameter(id, value);
    reverb.ClearBuffers();
    for (float &v : set_) v = -1.0f;
}

void CloudSeed::Update(const float *p, const Context &)
{
    Cloudseed::ReverbController &reverb = state_.As<State>().reverb;
    for (int i = 0; i <= kLevel; i++) {
        if (p[i] == set_[i]) continue;  // Each change works out every delay line again
        set_[i] = p[i];
        switch (i) {
            case kTime: reverb.SetParameter(Parameter::LateLineDecay, p[i]); break;
            case kSize: reverb.SetParameter(Parameter::LateLineSize, p[i]); break;
            case kPredelay: reverb.SetParameter(Parameter::TapPredelay, p[i]); break;
            case kLines: reverb.SetParameter(Parameter::LateLineCount, (p[i] - 0.5f) / 12.0f); break;
            case kDiffusion: reverb.SetParameter(Parameter::LateDiffuseFeedback, 0.9f * p[i]); break;
            case kEarly: reverb.SetParameter(Parameter::EarlyDiffuseEnabled, p[i]); break;
            case kMod:
                reverb.SetParameter(Parameter::LateLineModAmount, p[i]);
                reverb.SetParameter(Parameter::LateDiffuseModAmount, 0.5f * p[i]);
                break;
            case kRate:
                reverb.SetParameter(Parameter::LateLineModRate, p[i]);
                reverb.SetParameter(Parameter::LateDiffuseModRate, 0.7f * p[i]);
                break;
            case kLowcut: reverb.SetParameter(Parameter::LowCut, p[i]); break;
            case kHighcut: reverb.SetParameter(Parameter::HighCut, p[i]); break;
            default: reverb.SetParameter(Parameter::LateOut, p[i]); break;
        }
    }
}

void CloudSeed::Process(float *buf, size_t frames)
{
    float left[kMaxBlockFrames], right[kMaxBlockFrames];
    state_.As<State>().reverb.Process(buf, buf, left, right, (int) frames);
    for (size_t i = 0; i < frames; i++) buf[i] = 0.5f * (left[i] + right[i]);
}
