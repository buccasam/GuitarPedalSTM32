// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwVerbTiny.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::VerbTiny_ {
#include "airwindows/src/VerbTiny/VerbTiny.h"
#include "airwindows/src/VerbTiny/VerbTiny.cpp"
#include "airwindows/src/VerbTiny/VerbTinyProc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::VerbTiny_::VerbTiny;

const ParamDesc kParams[] = {
    {"replace", "Replace", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"derez", "Derez", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
    {"filter", "Filter", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
    {"wider", "Wider", 0.0f, 1.0f, 0.0f, "", Curve::Linear},
    {"drywet", "Dry/Wet", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0, 0, 0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwVerbTiny::AwVerbTiny(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwVerbTiny::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwVerbTiny::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwVerbTiny::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwVerbTiny::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
