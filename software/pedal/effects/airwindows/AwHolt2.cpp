// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwHolt2.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::Holt2_ {
#include "airwindows/src/Holt2/Holt2.h"
#include "airwindows/src/Holt2/Holt2.cpp"
#include "airwindows/src/Holt2/Holt2Proc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::Holt2_::Holt2;

const ParamDesc kParams[] = {
    {"freq", "Freq", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"reso", "Reso", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"poles", "Poles", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
    {"output", "Output", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
    {"drywet", "Dry/Wet", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0, 0, 0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwHolt2::AwHolt2(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwHolt2::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwHolt2::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwHolt2::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwHolt2::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
