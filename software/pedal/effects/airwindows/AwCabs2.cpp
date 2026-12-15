// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwCabs2.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::Cabs2_ {
#include "airwindows/src/Cabs2/Cabs2.h"
#include "airwindows/src/Cabs2/Cabs2.cpp"
#include "airwindows/src/Cabs2/Cabs2Proc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::Cabs2_::Cabs2;

const ParamDesc kParams[] = {
    {"lowpass", "Lowpass", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
    {"hipass", "Hipass", 0.0f, 1.0f, 0.0f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwCabs2::AwCabs2(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwCabs2::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwCabs2::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwCabs2::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwCabs2::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
