// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwADT.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::ADT_ {
#include "airwindows/src/ADT/ADT.h"
#include "airwindows/src/ADT/ADT.cpp"
#include "airwindows/src/ADT/ADTProc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::ADT_::ADT;

const ParamDesc kParams[] = {
    {"headrm", "Headrm", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"adelay", "A Delay", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"alevel", "A Level", 0.0f, 1.0f, 0.8f, "", Curve::Linear},
    {"bdelay", "B Delay", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"blevel", "B Level", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"output", "Output", 0.0f, 1.0f, 0.4f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0, 0, 0, 0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwADT::AwADT(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwADT::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwADT::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwADT::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwADT::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
