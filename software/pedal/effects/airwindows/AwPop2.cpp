// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwPop2.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::Pop2_ {
#include "airwindows/src/Pop2/Pop2.h"
#include "airwindows/src/Pop2/Pop2.cpp"
#include "airwindows/src/Pop2/Pop2Proc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::Pop2_::Pop2;

const ParamDesc kParams[] = {
    {"compres", "Compres", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"attack", "Attack", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"release", "Release", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"drive", "Drive", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"drywet", "Dry/Wet", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0, 0, 0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwPop2::AwPop2(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwPop2::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwPop2::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwPop2::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwPop2::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
