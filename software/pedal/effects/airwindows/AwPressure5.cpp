// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwPressure5.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::Pressure5_ {
#include "airwindows/src/Pressure5/Pressure5.h"
#include "airwindows/src/Pressure5/Pressure5.cpp"
#include "airwindows/src/Pressure5/Pressure5Proc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::Pressure5_::Pressure5;

const ParamDesc kParams[] = {
    {"pressre", "Pressre", 0.0f, 1.0f, 0.65f, "", Curve::Linear},
    {"speed", "Speed", 0.0f, 1.0f, 0.25f, "", Curve::Linear},
    {"mewines", "Mewines", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
    {"pawclaw", "PawClaw", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"output", "Output", 0.0f, 1.0f, 0.4f, "", Curve::Linear},
    {"drywet", "Dry/Wet", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0, 0, 0, 0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwPressure5::AwPressure5(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwPressure5::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwPressure5::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwPressure5::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwPressure5::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
