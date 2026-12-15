// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwVerbity2.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::Verbity2_ {
#include "airwindows/src/Verbity2/Verbity2.h"
#include "airwindows/src/Verbity2/Verbity2.cpp"
#include "airwindows/src/Verbity2/Verbity2Proc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::Verbity2_::Verbity2;

const ParamDesc kParams[] = {
    {"rmsize", "RmSize", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"sustain", "Sustain", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"mulch", "Mulch", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"wetness", "Wetness", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0, 0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwVerbity2::AwVerbity2(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwVerbity2::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwVerbity2::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwVerbity2::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwVerbity2::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
