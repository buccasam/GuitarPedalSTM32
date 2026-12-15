// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwTapeDelay2.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::TapeDelay2_ {
#include "airwindows/src/TapeDelay2/TapeDelay2.h"
#include "airwindows/src/TapeDelay2/TapeDelay2.cpp"
#include "airwindows/src/TapeDelay2/TapeDelay2Proc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::TapeDelay2_::TapeDelay2;

const ParamDesc kParams[] = {
    {"time", "Time", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
    {"regen", "Regen", 0.0f, 1.0f, 0.0f, "", Curve::Linear},
    {"freq", "Freq", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"reso", "Reso", 0.0f, 1.0f, 0.0f, "", Curve::Linear},
    {"flutter", "Flutter", 0.0f, 1.0f, 0.0f, "", Curve::Linear},
    {"drywet", "Dry/Wet", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0, 0, 0, 0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwTapeDelay2::AwTapeDelay2(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwTapeDelay2::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwTapeDelay2::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwTapeDelay2::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwTapeDelay2::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
