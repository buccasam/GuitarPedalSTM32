// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwTremolo.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::Tremolo_ {
#include "airwindows/src/Tremolo/Tremolo.h"
#include "airwindows/src/Tremolo/Tremolo.cpp"
#include "airwindows/src/Tremolo/TremoloProc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::Tremolo_::Tremolo;

const ParamDesc kParams[] = {
    {"speed", "Speed", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"depth", "Depth", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwTremolo::AwTremolo(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwTremolo::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwTremolo::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwTremolo::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwTremolo::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
