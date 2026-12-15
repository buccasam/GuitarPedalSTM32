// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwGuitarConditioner.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::GuitarConditioner_ {
#include "airwindows/src/GuitarConditioner/GuitarConditioner.h"
#include "airwindows/src/GuitarConditioner/GuitarConditioner.cpp"
#include "airwindows/src/GuitarConditioner/GuitarConditionerProc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::GuitarConditioner_::GuitarConditioner;

const ParamDesc kParams[] = {
};
const unsigned char kSteps[] = {};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwGuitarConditioner::AwGuitarConditioner(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwGuitarConditioner::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwGuitarConditioner::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwGuitarConditioner::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwGuitarConditioner::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
