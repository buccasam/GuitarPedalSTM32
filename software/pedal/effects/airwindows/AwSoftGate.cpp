// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwSoftGate.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::SoftGate_ {
#include "airwindows/src/SoftGate/SoftGate.h"
#include "airwindows/src/SoftGate/SoftGate.cpp"
#include "airwindows/src/SoftGate/SoftGateProc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::SoftGate_::SoftGate;

const ParamDesc kParams[] = {
    {"thresh", "Thresh", 0.0f, 1.0f, 0.3f, "", Curve::Linear},
    {"darken", "Darken", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"silence", "Silence", 0.0f, 1.0f, 0.0f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwSoftGate::AwSoftGate(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwSoftGate::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwSoftGate::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwSoftGate::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwSoftGate::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
