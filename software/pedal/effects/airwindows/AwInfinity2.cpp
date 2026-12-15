// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwInfinity2.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::Infinity2_ {
#include "airwindows/src/Infinity2/Infinity2.h"
#include "airwindows/src/Infinity2/Infinity2.cpp"
#include "airwindows/src/Infinity2/Infinity2Proc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::Infinity2_::Infinity2;

const ParamDesc kParams[] = {
    {"filter", "Filter", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
    {"size", "Size", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"damping", "Damping", 0.0f, 1.0f, 0.0f, "", Curve::Linear},
    {"allpass", "Allpass", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
    {"feedback", "Feedback", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
    {"drywet", "Dry/Wet", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0, 0, 0, 0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwInfinity2::AwInfinity2(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwInfinity2::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwInfinity2::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwInfinity2::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwInfinity2::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
