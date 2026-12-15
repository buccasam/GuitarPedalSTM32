// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwMV2.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::MV2_ {
#include "airwindows/src/MV2/MV2.h"
#include "airwindows/src/MV2/MV2.cpp"
#include "airwindows/src/MV2/MV2Proc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::MV2_::MV2;

const ParamDesc kParams[] = {
    {"depth", "Depth", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"bright", "Bright", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"regen", "Regen", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"output", "Output", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
    {"drywet", "Dry/Wet", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0, 0, 0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwMV2::AwMV2(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwMV2::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwMV2::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwMV2::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwMV2::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
