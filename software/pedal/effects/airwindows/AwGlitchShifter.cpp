// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwGlitchShifter.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::GlitchShifter_ {
#include "airwindows/src/GlitchShifter/GlitchShifter.h"
#include "airwindows/src/GlitchShifter/GlitchShifter.cpp"
#include "airwindows/src/GlitchShifter/GlitchShifterProc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::GlitchShifter_::GlitchShifter;

const ParamDesc kParams[] = {
    {"note", "Note", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"trim", "Trim", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"tighten", "Tighten", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"feedbck", "Feedbck", 0.0f, 1.0f, 0.0f, "", Curve::Linear},
    {"drywet", "Dry/Wet", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0, 0, 0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwGlitchShifter::AwGlitchShifter(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwGlitchShifter::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwGlitchShifter::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwGlitchShifter::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwGlitchShifter::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
