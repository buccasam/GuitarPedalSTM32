// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwGalactic3.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::Galactic3_ {
#include "airwindows/src/Galactic3/Galactic3.h"
#include "airwindows/src/Galactic3/Galactic3.cpp"
#include "airwindows/src/Galactic3/Galactic3Proc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::Galactic3_::Galactic3;

const ParamDesc kParams[] = {
    {"replace", "Replace", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"brightns", "Brightns", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"detune", "Detune", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"derez", "Derez", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
    {"bigness", "Bigness", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
    {"drywet", "Dry/Wet", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0, 0, 0, 0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwGalactic3::AwGalactic3(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwGalactic3::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwGalactic3::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwGalactic3::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwGalactic3::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
