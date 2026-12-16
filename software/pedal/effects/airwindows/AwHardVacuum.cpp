// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwHardVacuum.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::HardVacuum_ {
#include "airwindows/src/HardVacuum/HardVacuum.h"
#include "airwindows/src/HardVacuum/HardVacuum.cpp"
#include "airwindows/src/HardVacuum/HardVacuumProc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::HardVacuum_::HardVacuum;

const ParamDesc kParams[] = {
    {"drive", "Drive", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
    {"warmth", "Warmth", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"aura", "Aura", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"output", "Output", 0.0f, 1.0f, 0.3f, "", Curve::Linear},
    {"drywet", "Dry/Wet", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0, 0, 0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwHardVacuum::AwHardVacuum(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwHardVacuum::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwHardVacuum::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwHardVacuum::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwHardVacuum::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
