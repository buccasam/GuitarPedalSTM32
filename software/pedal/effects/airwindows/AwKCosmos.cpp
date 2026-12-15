// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwKCosmos.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::kCosmos_ {
#include "airwindows/src/kCosmos/kCosmos.h"
#include "airwindows/src/kCosmos/kCosmos.cpp"
#include "airwindows/src/kCosmos/kCosmosProc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::kCosmos_::kCosmos;

const ParamDesc kParams[] = {
    {"regen", "Regen", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"derez", "Derez", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
    {"filter", "Filter", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"earlyrf", "EarlyRF", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"predlay", "Predlay", 0.0f, 1.0f, 0.0f, "", Curve::Linear},
    {"drywet", "Dry/Wet", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0, 0, 0, 0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwKCosmos::AwKCosmos(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwKCosmos::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwKCosmos::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwKCosmos::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwKCosmos::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
