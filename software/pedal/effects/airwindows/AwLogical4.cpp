// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwLogical4.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::Logical4_ {
#include "airwindows/src/Logical4/Logical4.h"
#include "airwindows/src/Logical4/Logical4.cpp"
#include "airwindows/src/Logical4/Logical4Proc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::Logical4_::Logical4;

const ParamDesc kParams[] = {
    {"threshold", "Threshold", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"ratio", "Ratio", 0.0f, 1.0f, 0.2f, "", Curve::Linear},
    {"speed", "Speed", 0.0f, 1.0f, 0.192020202020202f, "", Curve::Linear},
    {"makeupgn", "MakeupGn", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"drywet", "Dry/Wet", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0, 0, 0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwLogical4::AwLogical4(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwLogical4::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwLogical4::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwLogical4::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwLogical4::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
