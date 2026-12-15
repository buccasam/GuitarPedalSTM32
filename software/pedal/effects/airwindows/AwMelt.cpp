// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwMelt.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::Melt_ {
#include "airwindows/src/Melt/Melt.h"
#include "airwindows/src/Melt/Melt.cpp"
#include "airwindows/src/Melt/MeltProc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::Melt_::Melt;

const ParamDesc kParams[] = {
    {"depth", "Depth", 0.0f, 1.0f, 0.25f, "", Curve::Linear},
    {"range", "Range", 0.0f, 1.0f, 0.75f, "", Curve::Linear},
    {"output", "Output", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
    {"drywet", "Dry/Wet", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0, 0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwMelt::AwMelt(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwMelt::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwMelt::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwMelt::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwMelt::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
