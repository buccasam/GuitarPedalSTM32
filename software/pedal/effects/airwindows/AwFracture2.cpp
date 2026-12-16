// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwFracture2.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::Fracture2_ {
#include "airwindows/src/Fracture2/Fracture2.h"
#include "airwindows/src/Fracture2/Fracture2.cpp"
#include "airwindows/src/Fracture2/Fracture2Proc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::Fracture2_::Fracture2;

const ParamDesc kParams[] = {
    {"drive", "Drive", 0.0f, 1.0f, 0.3f, "", Curve::Linear},
    {"fractre", "Fractre", 0.0f, 1.0f, 0.3f, "", Curve::Linear},
    {"thresh", "Thresh", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"output", "Output", 0.0f, 1.0f, 0.2f, "", Curve::Linear},
    {"drywet", "Dry/Wet", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0, 0, 0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwFracture2::AwFracture2(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwFracture2::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwFracture2::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwFracture2::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwFracture2::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
