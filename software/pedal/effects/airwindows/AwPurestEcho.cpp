// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwPurestEcho.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::PurestEcho_ {
#include "airwindows/src/PurestEcho/PurestEcho.h"
#include "airwindows/src/PurestEcho/PurestEcho.cpp"
#include "airwindows/src/PurestEcho/PurestEchoProc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::PurestEcho_::PurestEcho;

const ParamDesc kParams[] = {
    {"time", "Time", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
    {"tap1", "Tap 1", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
    {"tap2", "Tap 2", 0.0f, 1.0f, 0.0f, "", Curve::Linear},
    {"tap3", "Tap 3", 0.0f, 1.0f, 0.0f, "", Curve::Linear},
    {"tap4", "Tap 4", 0.0f, 1.0f, 0.0f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0, 0, 0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwPurestEcho::AwPurestEcho(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwPurestEcho::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwPurestEcho::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwPurestEcho::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwPurestEcho::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
