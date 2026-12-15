// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwGringer.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::Gringer_ {
#include "airwindows/src/Gringer/Gringer.h"
#include "airwindows/src/Gringer/Gringer.cpp"
#include "airwindows/src/Gringer/GringerProc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::Gringer_::Gringer;

const ParamDesc kParams[] = {
};
const unsigned char kSteps[] = {};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwGringer::AwGringer(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwGringer::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwGringer::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwGringer::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwGringer::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
