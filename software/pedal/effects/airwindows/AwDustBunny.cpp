// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwDustBunny.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::DustBunny_ {
#include "airwindows/src/DustBunny/DustBunny.h"
#include "airwindows/src/DustBunny/DustBunny.cpp"
#include "airwindows/src/DustBunny/DustBunnyProc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::DustBunny_::DustBunny;

const ParamDesc kParams[] = {
    {"bunny", "Bunny", 0.0f, 1.0f, 0.7f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwDustBunny::AwDustBunny(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwDustBunny::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwDustBunny::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwDustBunny::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwDustBunny::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
