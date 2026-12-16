// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwEdge.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::Edge_ {
#include "airwindows/src/Edge/Edge.h"
#include "airwindows/src/Edge/Edge.cpp"
#include "airwindows/src/Edge/EdgeProc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::Edge_::Edge;

const ParamDesc kParams[] = {
    {"gain", "Gain", 0.0f, 1.0f, 0.4f, "", Curve::Linear},
    {"lowpass", "Lowpass", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
    {"highpass", "Highpass", 0.0f, 1.0f, 0.0f, "", Curve::Linear},
    {"output", "Output", 0.0f, 1.0f, 0.1f, "", Curve::Linear},
    {"drywet", "Dry/Wet", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0, 0, 0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwEdge::AwEdge(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwEdge::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwEdge::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwEdge::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwEdge::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
