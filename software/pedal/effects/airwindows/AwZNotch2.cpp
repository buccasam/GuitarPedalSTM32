// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwZNotch2.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::ZNotch2_ {
#include "airwindows/src/ZNotch2/ZNotch2.h"
#include "airwindows/src/ZNotch2/ZNotch2.cpp"
#include "airwindows/src/ZNotch2/ZNotch2Proc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::ZNotch2_::ZNotch2;

const ParamDesc kParams[] = {
    {"input", "Input", 0.0f, 1.0f, 0.1f, "", Curve::Linear},
    {"freq", "Freq", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"output", "Output", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
    {"poles", "Poles", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0, 0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwZNotch2::AwZNotch2(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwZNotch2::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwZNotch2::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwZNotch2::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwZNotch2::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
