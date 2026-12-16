// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwCapacitor2.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::Capacitor2_ {
#include "airwindows/src/Capacitor2/Capacitor2.h"
#include "airwindows/src/Capacitor2/Capacitor2.cpp"
#include "airwindows/src/Capacitor2/Capacitor2Proc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::Capacitor2_::Capacitor2;

const ParamDesc kParams[] = {
    {"lowpass", "Lowpass", 0.0f, 1.0f, 0.7f, "", Curve::Linear},
    {"highpass", "Highpass", 0.0f, 1.0f, 0.1f, "", Curve::Linear},
    {"nonlin", "NonLin", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"drywet", "Dry/Wet", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0, 0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwCapacitor2::AwCapacitor2(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwCapacitor2::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwCapacitor2::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwCapacitor2::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwCapacitor2::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
