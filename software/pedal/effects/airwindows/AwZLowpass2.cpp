// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwZLowpass2.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::ZLowpass2_ {
#include "airwindows/src/ZLowpass2/ZLowpass2.h"
#include "airwindows/src/ZLowpass2/ZLowpass2.cpp"
#include "airwindows/src/ZLowpass2/ZLowpass2Proc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::ZLowpass2_::ZLowpass2;

const ParamDesc kParams[] = {
    {"input", "Input", 0.0f, 1.0f, 0.1f, "", Curve::Linear},
    {"freq", "Freq", 0.0f, 1.0f, 0.35f, "", Curve::Linear},
    {"output", "Output", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"poles", "Poles", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0, 0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwZLowpass2::AwZLowpass2(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwZLowpass2::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwZLowpass2::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwZLowpass2::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwZLowpass2::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
