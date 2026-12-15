// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwPitchNasty.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::PitchNasty_ {
#include "airwindows/src/PitchNasty/PitchNasty.h"
#include "airwindows/src/PitchNasty/PitchNasty.cpp"
#include "airwindows/src/PitchNasty/PitchNastyProc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::PitchNasty_::PitchNasty;

const ParamDesc kParams[] = {
    {"note", "Note", 0.0f, 1.0f, 0.0f, "", Curve::Linear},
    {"bend", "Bend", 0.0f, 1.0f, 0.0f, "", Curve::Linear},
    {"grind", "Grind", 0.0f, 1.0f, 0.25f, "", Curve::Linear},
    {"feedbck", "Feedbck", 0.0f, 1.0f, 0.0f, "", Curve::Linear},
    {"output", "Output", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
    {"drywet", "Dry/Wet", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0, 0, 0, 0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwPitchNasty::AwPitchNasty(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwPitchNasty::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwPitchNasty::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwPitchNasty::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwPitchNasty::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
