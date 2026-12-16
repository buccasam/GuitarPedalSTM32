// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwGalacticVibe.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::GalacticVibe_ {
#include "airwindows/src/GalacticVibe/GalacticVibe.h"
#include "airwindows/src/GalacticVibe/GalacticVibe.cpp"
#include "airwindows/src/GalacticVibe/GalacticVibeProc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::GalacticVibe_::GalacticVibe;

const ParamDesc kParams[] = {
    {"drift", "Drift", 0.0f, 1.0f, 0.15f, "", Curve::Linear},
    {"drywet", "Dry/Wet", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwGalacticVibe::AwGalacticVibe(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwGalacticVibe::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwGalacticVibe::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwGalacticVibe::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwGalacticVibe::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
