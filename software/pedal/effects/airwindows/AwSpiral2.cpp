// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwSpiral2.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::Spiral2_ {
#include "airwindows/src/Spiral2/Spiral2.h"
#include "airwindows/src/Spiral2/Spiral2.cpp"
#include "airwindows/src/Spiral2/Spiral2Proc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::Spiral2_::Spiral2;

const ParamDesc kParams[] = {
    {"input", "Input", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
    {"highpass", "Highpass", 0.0f, 1.0f, 0.0f, "", Curve::Linear},
    {"presence", "Presence", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"output", "Output", 0.0f, 1.0f, 0.3f, "", Curve::Linear},
    {"drywet", "Dry/Wet", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0, 0, 0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwSpiral2::AwSpiral2(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwSpiral2::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwSpiral2::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwSpiral2::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwSpiral2::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
