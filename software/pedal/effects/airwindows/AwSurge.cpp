// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwSurge.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::Surge_ {
#include "airwindows/src/Surge/Surge.h"
#include "airwindows/src/Surge/Surge.cpp"
#include "airwindows/src/Surge/SurgeProc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::Surge_::Surge;

const ParamDesc kParams[] = {
    {"surge", "Surge", 0.0f, 1.0f, 0.0f, "", Curve::Linear},
    {"drywet", "Dry/Wet", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwSurge::AwSurge(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwSurge::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwSurge::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwSurge::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwSurge::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
