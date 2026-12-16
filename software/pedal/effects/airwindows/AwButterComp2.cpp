// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwButterComp2.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::ButterComp2_ {
#include "airwindows/src/ButterComp2/ButterComp2.h"
#include "airwindows/src/ButterComp2/ButterComp2.cpp"
#include "airwindows/src/ButterComp2/ButterComp2Proc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::ButterComp2_::ButterComp2;

const ParamDesc kParams[] = {
    {"compress", "Compress", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
    {"output", "Output", 0.0f, 1.0f, 0.4f, "", Curve::Linear},
    {"drywet", "Dry/Wet", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwButterComp2::AwButterComp2(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwButterComp2::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwButterComp2::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwButterComp2::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwButterComp2::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
