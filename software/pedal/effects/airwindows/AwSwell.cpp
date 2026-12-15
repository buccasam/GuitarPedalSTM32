// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwSwell.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::Swell_ {
#include "airwindows/src/Swell/Swell.h"
#include "airwindows/src/Swell/Swell.cpp"
#include "airwindows/src/Swell/SwellProc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::Swell_::Swell;

const ParamDesc kParams[] = {
    {"thresh", "Thresh", 0.0f, 1.0f, 0.05f, "", Curve::Linear},
    {"swell", "Swell", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"drywet", "Dry/Wet", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwSwell::AwSwell(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwSwell::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwSwell::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwSwell::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwSwell::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
