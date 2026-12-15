// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwDistortion.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::Distortion_ {
#include "airwindows/src/Distortion/Distortion.h"
#include "airwindows/src/Distortion/Distortion.cpp"
#include "airwindows/src/Distortion/DistortionProc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::Distortion_::Distortion;

const char *const kModeLabels[] = {"Density", "Drive", "Spiral", "Mojo", "Dyno"};
const ParamDesc kParams[] = {
    {"input", "Input", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"mode", "Mode", 0.0f, 4.0f, 2.0f, "", Curve::Stepped, kModeLabels},
    {"output", "Output", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"drywet", "Dry/Wet", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 5, 0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwDistortion::AwDistortion(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwDistortion::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwDistortion::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwDistortion::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwDistortion::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
