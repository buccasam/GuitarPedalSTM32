// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwDensity2.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::Density2_ {
#include "airwindows/src/Density2/Density2.h"
#include "airwindows/src/Density2/Density2.cpp"
#include "airwindows/src/Density2/Density2Proc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::Density2_::Density2;

const ParamDesc kParams[] = {
    {"density", "Density", 0.0f, 1.0f, 0.65f, "", Curve::Linear},
    {"highpass", "Highpass", 0.0f, 1.0f, 0.0f, "", Curve::Linear},
    {"output", "Output", 0.0f, 1.0f, 0.2f, "", Curve::Linear},
    {"drywet", "Dry/Wet", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0, 0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwDensity2::AwDensity2(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwDensity2::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwDensity2::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwDensity2::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwDensity2::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
