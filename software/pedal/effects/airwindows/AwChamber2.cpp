// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwChamber2.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::Chamber2_ {
#include "airwindows/src/Chamber2/Chamber2.h"
#include "airwindows/src/Chamber2/Chamber2.cpp"
#include "airwindows/src/Chamber2/Chamber2Proc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::Chamber2_::Chamber2;

const ParamDesc kParams[] = {
    {"delay", "Delay", 0.0f, 1.0f, 0.34f, "", Curve::Linear},
    {"regen", "Regen", 0.0f, 1.0f, 0.31f, "", Curve::Linear},
    {"thick", "Thick", 0.0f, 1.0f, 0.28f, "", Curve::Linear},
    {"wet", "Wet", 0.0f, 1.0f, 0.25f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0, 0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwChamber2::AwChamber2(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwChamber2::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwChamber2::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwChamber2::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwChamber2::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
