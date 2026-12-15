// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwNonlinearSpace.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::NonlinearSpace_ {
#include "airwindows/src/NonlinearSpace/NonlinearSpace.h"
#include "airwindows/src/NonlinearSpace/NonlinearSpace.cpp"
#include "airwindows/src/NonlinearSpace/NonlinearSpaceProc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::NonlinearSpace_::NonlinearSpace;

const char *const kSmprateLabels[] = {"16K", "32K", "44.1K", "48K", "64K", "88.2K", "96K"};
const ParamDesc kParams[] = {
    {"smprate", "SmpRate", 0.0f, 6.0f, 2.0f, "", Curve::Stepped, kSmprateLabels},
    {"livenes", "Livenes", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"treble", "Treble", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"bass", "Bass", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"nonlin", "Nonlin", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"drywet", "Dry/Wet", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
};
const unsigned char kSteps[] = {7, 0, 0, 0, 0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwNonlinearSpace::AwNonlinearSpace(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwNonlinearSpace::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwNonlinearSpace::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwNonlinearSpace::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwNonlinearSpace::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
