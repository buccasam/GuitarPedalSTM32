// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwBaxandall2.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::Baxandall2_ {
#include "airwindows/src/Baxandall2/Baxandall2.h"
#include "airwindows/src/Baxandall2/Baxandall2.cpp"
#include "airwindows/src/Baxandall2/Baxandall2Proc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::Baxandall2_::Baxandall2;

const ParamDesc kParams[] = {
    {"treble", "Treble", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"bass", "Bass", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwBaxandall2::AwBaxandall2(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwBaxandall2::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwBaxandall2::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwBaxandall2::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwBaxandall2::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
