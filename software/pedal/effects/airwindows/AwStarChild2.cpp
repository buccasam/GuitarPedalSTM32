// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwStarChild2.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::StarChild2_ {
#include "airwindows/src/StarChild2/StarChild2.h"
#include "airwindows/src/StarChild2/StarChild2.cpp"
#include "airwindows/src/StarChild2/StarChild2Proc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::StarChild2_::StarChild2;

const ParamDesc kParams[] = {
    {"sustain", "Sustain", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
    {"grain", "Grain", 0.0f, 1.0f, 0.7f, "", Curve::Linear},
    {"drywet", "Dry/Wet", 0.0f, 1.0f, 0.2f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwStarChild2::AwStarChild2(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwStarChild2::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwStarChild2::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwStarChild2::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwStarChild2::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
