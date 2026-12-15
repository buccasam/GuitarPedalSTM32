// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwToVinyl4.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::ToVinyl4_ {
#include "airwindows/src/ToVinyl4/ToVinyl4.h"
#include "airwindows/src/ToVinyl4/ToVinyl4.cpp"
#include "airwindows/src/ToVinyl4/ToVinyl4Proc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::ToVinyl4_::ToVinyl4;

const ParamDesc kParams[] = {
    {"midhip", "Mid HiP", 0.0f, 1.0f, 0.203419f, "", Curve::Linear},
    {"sidehip", "SideHiP", 0.0f, 1.0f, 0.3424051f, "", Curve::Linear},
    {"hlimit", "H Limit", 0.0f, 1.0f, 0.32f, "", Curve::Linear},
    {"gvwear", "Gv Wear", 0.0f, 1.0f, 0.064f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0, 0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwToVinyl4::AwToVinyl4(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwToVinyl4::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwToVinyl4::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwToVinyl4::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwToVinyl4::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
