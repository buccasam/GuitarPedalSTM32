// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwReverb.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::Reverb_ {
#include "airwindows/src/Reverb/Reverb.h"
#include "airwindows/src/Reverb/Reverb.cpp"
#include "airwindows/src/Reverb/ReverbProc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::Reverb_::Reverb;

const ParamDesc kParams[] = {
    {"big", "Big", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"wet", "Wet", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwReverb::AwReverb(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwReverb::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwReverb::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwReverb::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwReverb::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
