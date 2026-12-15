// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwPowerSag2.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::PowerSag2_ {
#include "airwindows/src/PowerSag2/PowerSag2.h"
#include "airwindows/src/PowerSag2/PowerSag2.cpp"
#include "airwindows/src/PowerSag2/PowerSag2Proc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::PowerSag2_::PowerSag2;

const ParamDesc kParams[] = {
    {"range", "Range", 0.0f, 1.0f, 0.3f, "", Curve::Linear},
    {"invwet", "Inv/Wet", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwPowerSag2::AwPowerSag2(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwPowerSag2::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwPowerSag2::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwPowerSag2::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwPowerSag2::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
