// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwResEQ2.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::ResEQ2_ {
#include "airwindows/src/ResEQ2/ResEQ2.h"
#include "airwindows/src/ResEQ2/ResEQ2.cpp"
#include "airwindows/src/ResEQ2/ResEQ2Proc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::ResEQ2_::ResEQ2;

const ParamDesc kParams[] = {
    {"msweep", "MSweep", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"mboost", "MBoost", 0.0f, 1.0f, 0.6f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwResEQ2::AwResEQ2(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwResEQ2::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwResEQ2::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwResEQ2::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwResEQ2::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
