// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwBrightAmbience3.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::BrightAmbience3_ {
#include "airwindows/src/BrightAmbience3/BrightAmbience3.h"
#include "airwindows/src/BrightAmbience3/BrightAmbience3.cpp"
#include "airwindows/src/BrightAmbience3/BrightAmbience3Proc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::BrightAmbience3_::BrightAmbience3;

const ParamDesc kParams[] = {
    {"start", "Start", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
    {"length", "Length", 0.0f, 1.0f, 0.0f, "", Curve::Linear},
    {"feedback", "Feedback", 0.0f, 1.0f, 0.0f, "", Curve::Linear},
    {"drywet", "Dry/Wet", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0, 0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwBrightAmbience3::AwBrightAmbience3(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwBrightAmbience3::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwBrightAmbience3::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwBrightAmbience3::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwBrightAmbience3::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
