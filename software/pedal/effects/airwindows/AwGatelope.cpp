// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwGatelope.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::Gatelope_ {
#include "airwindows/src/Gatelope/Gatelope.h"
#include "airwindows/src/Gatelope/Gatelope.cpp"
#include "airwindows/src/Gatelope/GatelopeProc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::Gatelope_::Gatelope;

const ParamDesc kParams[] = {
    {"thresh", "Thresh", 0.0f, 1.0f, 0.0f, "", Curve::Linear},
    {"trebsus", "TrebSus", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
    {"basssus", "BassSus", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"attacks", "AttackS", 0.0f, 1.0f, 0.0f, "", Curve::Linear},
    {"drywet", "Dry/Wet", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0, 0, 0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwGatelope::AwGatelope(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwGatelope::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwGatelope::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwGatelope::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwGatelope::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
