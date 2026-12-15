// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwVibrato.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::Vibrato_ {
#include "airwindows/src/Vibrato/Vibrato.h"
#include "airwindows/src/Vibrato/Vibrato.cpp"
#include "airwindows/src/Vibrato/VibratoProc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::Vibrato_::Vibrato;

const ParamDesc kParams[] = {
    {"speed", "Speed", 0.0f, 1.0f, 0.3f, "", Curve::Linear},
    {"depth", "Depth", 0.0f, 1.0f, 0.0f, "", Curve::Linear},
    {"fmspeed", "FMSpeed", 0.0f, 1.0f, 0.4f, "", Curve::Linear},
    {"fmdepth", "FMDepth", 0.0f, 1.0f, 0.0f, "", Curve::Linear},
    {"invwet", "Inv/Wet", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0, 0, 0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwVibrato::AwVibrato(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwVibrato::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwVibrato::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwVibrato::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwVibrato::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
