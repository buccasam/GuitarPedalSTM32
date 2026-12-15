// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwRingModulator.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::RingModulator_ {
#include "airwindows/src/RingModulator/RingModulator.h"
#include "airwindows/src/RingModulator/RingModulator.cpp"
#include "airwindows/src/RingModulator/RingModulatorProc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::RingModulator_::RingModulator;

const ParamDesc kParams[] = {
    {"freq", "Freq", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"pb", "Freq", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"soar", "Soar", 0.0f, 1.0f, 0.0f, "", Curve::Linear},
    {"drywet", "Dry/Wet", 0.0f, 1.0f, 0.0f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0, 0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwRingModulator::AwRingModulator(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwRingModulator::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwRingModulator::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwRingModulator::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwRingModulator::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
