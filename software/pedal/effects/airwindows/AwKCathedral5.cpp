// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwKCathedral5.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::kCathedral5_ {
#include "airwindows/src/kCathedral5/kCathedral5.h"
#include "airwindows/src/kCathedral5/kCathedral5.cpp"
#include "airwindows/src/kCathedral5/kCathedral5Proc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::kCathedral5_::kCathedral5;

const ParamDesc kParams[] = {
    {"regen", "Regen", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"derez", "Derez", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"filter", "Filter", 0.0f, 1.0f, 0.24f, "", Curve::Linear},
    {"earlyrf", "EarlyRF", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"positin", "Positin", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"drywet", "Dry/Wet", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0, 0, 0, 0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwKCathedral5::AwKCathedral5(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwKCathedral5::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwKCathedral5::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwKCathedral5::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwKCathedral5::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
