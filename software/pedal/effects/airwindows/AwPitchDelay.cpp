// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwPitchDelay.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::PitchDelay_ {
#include "airwindows/src/PitchDelay/PitchDelay.h"
#include "airwindows/src/PitchDelay/PitchDelay.cpp"
#include "airwindows/src/PitchDelay/PitchDelayProc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::PitchDelay_::PitchDelay;

const ParamDesc kParams[] = {
    {"time", "Time", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
    {"regen", "Regen", 0.0f, 1.0f, 0.0f, "", Curve::Linear},
    {"freq", "Freq", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"reso", "Reso", 0.0f, 1.0f, 0.0f, "", Curve::Linear},
    {"pitch", "Pitch", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"drywet", "Dry/Wet", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0, 0, 0, 0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwPitchDelay::AwPitchDelay(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwPitchDelay::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwPitchDelay::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwPitchDelay::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwPitchDelay::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
