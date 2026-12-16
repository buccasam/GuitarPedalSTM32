// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwDeRez3.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::DeRez3_ {
#include "airwindows/src/DeRez3/DeRez3.h"
#include "airwindows/src/DeRez3/DeRez3.cpp"
#include "airwindows/src/DeRez3/DeRez3Proc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::DeRez3_::DeRez3;

const ParamDesc kParams[] = {
    {"rate", "Rate", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"rez", "Rez", 0.0f, 1.0f, 0.3f, "", Curve::Linear},
    {"drywet", "Dry/Wet", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwDeRez3::AwDeRez3(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwDeRez3::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwDeRez3::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwDeRez3::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwDeRez3::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
