// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwClearCoat.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::ClearCoat_ {
#include "airwindows/src/ClearCoat/ClearCoat.h"
#include "airwindows/src/ClearCoat/ClearCoat.cpp"
#include "airwindows/src/ClearCoat/ClearCoatProc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::ClearCoat_::ClearCoat;

const ParamDesc kParams[] = {
    {"select", "Select", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"drywet", "Dry/Wet", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwClearCoat::AwClearCoat(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwClearCoat::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwClearCoat::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwClearCoat::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwClearCoat::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
