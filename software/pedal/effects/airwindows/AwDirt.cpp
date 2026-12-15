// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwDirt.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::Dirt_ {
#include "airwindows/src/Dirt/Dirt.h"
#include "airwindows/src/Dirt/Dirt.cpp"
#include "airwindows/src/Dirt/DirtProc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::Dirt_::Dirt;

const ParamDesc kParams[] = {
    {"gain", "Gain", 0.0f, 1.0f, 0.1f, "", Curve::Linear},
    {"lowpass", "Lowpass", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
    {"highpass", "Highpass", 0.0f, 1.0f, 0.0f, "", Curve::Linear},
    {"output", "Output", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
    {"drywet", "Dry/Wet", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0, 0, 0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwDirt::AwDirt(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwDirt::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwDirt::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwDirt::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwDirt::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
