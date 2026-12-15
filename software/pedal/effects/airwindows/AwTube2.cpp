// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwTube2.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::Tube2_ {
#include "airwindows/src/Tube2/Tube2.h"
#include "airwindows/src/Tube2/Tube2.cpp"
#include "airwindows/src/Tube2/Tube2Proc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::Tube2_::Tube2;

const ParamDesc kParams[] = {
    {"input", "Input", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"tube", "Tube", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwTube2::AwTube2(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwTube2::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwTube2::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwTube2::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwTube2::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
