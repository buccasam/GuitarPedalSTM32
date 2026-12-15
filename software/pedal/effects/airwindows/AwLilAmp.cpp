// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwLilAmp.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::LilAmp_ {
#include "airwindows/src/LilAmp/LilAmp.h"
#include "airwindows/src/LilAmp/LilAmp.cpp"
#include "airwindows/src/LilAmp/LilAmpProc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::LilAmp_::LilAmp;

const ParamDesc kParams[] = {
    {"gain", "Gain", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"tone", "Tone", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"output", "Output", 0.0f, 1.0f, 0.8f, "", Curve::Linear},
    {"drywet", "Dry/Wet", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0, 0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwLilAmp::AwLilAmp(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwLilAmp::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwLilAmp::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwLilAmp::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwLilAmp::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
