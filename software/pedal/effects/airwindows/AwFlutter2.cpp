// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwFlutter2.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::Flutter2_ {
#include "airwindows/src/Flutter2/Flutter2.h"
#include "airwindows/src/Flutter2/Flutter2.cpp"
#include "airwindows/src/Flutter2/Flutter2Proc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::Flutter2_::Flutter2;

const ParamDesc kParams[] = {
    {"flutter", "Flutter", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"speed", "Speed", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"drywet", "Dry/Wet", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwFlutter2::AwFlutter2(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwFlutter2::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwFlutter2::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwFlutter2::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwFlutter2::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
