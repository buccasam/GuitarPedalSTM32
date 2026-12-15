// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwGrooveWear.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::GrooveWear_ {
#include "airwindows/src/GrooveWear/GrooveWear.h"
#include "airwindows/src/GrooveWear/GrooveWear.cpp"
#include "airwindows/src/GrooveWear/GrooveWearProc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::GrooveWear_::GrooveWear;

const ParamDesc kParams[] = {
    {"wear", "Wear", 0.0f, 1.0f, 0.064f, "", Curve::Linear},
    {"drywet", "Dry/Wet", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwGrooveWear::AwGrooveWear(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwGrooveWear::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwGrooveWear::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwGrooveWear::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwGrooveWear::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
