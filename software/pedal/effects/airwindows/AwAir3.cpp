// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwAir3.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::Air3_ {
#include "airwindows/src/Air3/Air3.h"
#include "airwindows/src/Air3/Air3.cpp"
#include "airwindows/src/Air3/Air3Proc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::Air3_::Air3;

const ParamDesc kParams[] = {
    {"air", "Air", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"gnd", "Gnd", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwAir3::AwAir3(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwAir3::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwAir3::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwAir3::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwAir3::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
