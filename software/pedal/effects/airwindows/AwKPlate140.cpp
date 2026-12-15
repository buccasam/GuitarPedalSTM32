// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwKPlate140.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::kPlate140_ {
#include "airwindows/src/kPlate140/kPlate140.h"
#include "airwindows/src/kPlate140/kPlate140.cpp"
#include "airwindows/src/kPlate140/kPlate140Proc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::kPlate140_::kPlate140;

const ParamDesc kParams[] = {
    {"input", "Input", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
    {"regen", "Regen", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"derez", "DeRez", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
    {"predlay", "Predlay", 0.0f, 1.0f, 0.0f, "", Curve::Linear},
    {"wetness", "Wetness", 0.0f, 1.0f, 0.25f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0, 0, 0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwKPlate140::AwKPlate140(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwKPlate140::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwKPlate140::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwKPlate140::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwKPlate140::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
