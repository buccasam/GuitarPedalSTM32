// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwBassAmp.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::BassAmp_ {
#include "airwindows/src/BassAmp/BassAmp.h"
#include "airwindows/src/BassAmp/BassAmp.cpp"
#include "airwindows/src/BassAmp/BassAmpProc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::BassAmp_::BassAmp;

const ParamDesc kParams[] = {
    {"high", "High", 0.0f, 1.0f, 0.75f, "", Curve::Linear},
    {"dry", "Dry", 0.0f, 1.0f, 0.0f, "", Curve::Linear},
    {"dub", "Dub", 0.0f, 1.0f, 0.75f, "", Curve::Linear},
    {"sub", "Sub", 0.0f, 1.0f, 0.0f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0, 0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwBassAmp::AwBassAmp(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwBassAmp::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwBassAmp::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwBassAmp::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwBassAmp::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
