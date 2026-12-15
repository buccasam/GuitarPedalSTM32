// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwChromeOxide.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::ChromeOxide_ {
#include "airwindows/src/ChromeOxide/ChromeOxide.h"
#include "airwindows/src/ChromeOxide/ChromeOxide.cpp"
#include "airwindows/src/ChromeOxide/ChromeOxideProc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::ChromeOxide_::ChromeOxide;

const ParamDesc kParams[] = {
    {"intense", "Intense", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"bias", "Bias", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwChromeOxide::AwChromeOxide(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwChromeOxide::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwChromeOxide::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwChromeOxide::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwChromeOxide::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
