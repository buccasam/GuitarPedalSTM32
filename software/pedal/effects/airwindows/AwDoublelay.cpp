// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwDoublelay.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::Doublelay_ {
#include "airwindows/src/Doublelay/Doublelay.h"
#include "airwindows/src/Doublelay/Doublelay.cpp"
#include "airwindows/src/Doublelay/DoublelayProc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::Doublelay_::Doublelay;

const ParamDesc kParams[] = {
    {"detune", "Detune", 0.0f, 1.0f, 0.2f, "", Curve::Linear},
    {"delayl", "Delay L", 0.0f, 1.0f, 0.1f, "", Curve::Linear},
    {"delayr", "Delay R", 0.0f, 1.0f, 0.2f, "", Curve::Linear},
    {"feedbk", "Feedbk", 0.0f, 1.0f, 0.0f, "", Curve::Linear},
    {"drywet", "Dry/Wet", 0.0f, 1.0f, 0.6f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0, 0, 0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwDoublelay::AwDoublelay(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwDoublelay::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwDoublelay::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwDoublelay::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwDoublelay::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
