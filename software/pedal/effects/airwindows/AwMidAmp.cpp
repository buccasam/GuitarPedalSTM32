// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwMidAmp.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::MidAmp_ {
#include "airwindows/src/MidAmp/MidAmp.h"
#include "airwindows/src/MidAmp/MidAmp.cpp"
#include "airwindows/src/MidAmp/MidAmpProc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::MidAmp_::MidAmp;

const ParamDesc kParams[] = {
    {"gain", "Gain", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"tone", "Tone", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"output", "Output", 0.0f, 1.0f, 0.8f, "", Curve::Linear},
    {"drywet", "Dry/Wet", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0, 0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwMidAmp::AwMidAmp(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwMidAmp::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwMidAmp::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwMidAmp::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwMidAmp::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
