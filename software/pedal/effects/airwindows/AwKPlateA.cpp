// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwKPlateA.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::kPlateA_ {
#include "airwindows/src/kPlateA/kPlateA.h"
#include "airwindows/src/kPlateA/kPlateA.cpp"
#include "airwindows/src/kPlateA/kPlateAProc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::kPlateA_::kPlateA;

const ParamDesc kParams[] = {
    {"inputpad", "InputPad", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
    {"damping", "Damping", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"lowcut", "Low Cut", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
    {"predelay", "Predelay", 0.0f, 1.0f, 0.0f, "", Curve::Linear},
    {"wetness", "Wetness", 0.0f, 1.0f, 0.25f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0, 0, 0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwKPlateA::AwKPlateA(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwKPlateA::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwKPlateA::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwKPlateA::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwKPlateA::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
