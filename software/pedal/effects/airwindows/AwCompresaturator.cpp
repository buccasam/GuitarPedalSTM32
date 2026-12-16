// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwCompresaturator.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::Compresaturator_ {
#include "airwindows/src/Compresaturator/Compresaturator.h"
#include "airwindows/src/Compresaturator/Compresaturator.cpp"
#include "airwindows/src/Compresaturator/CompresaturatorProc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::Compresaturator_::Compresaturator;

const ParamDesc kParams[] = {
    {"drive", "Drive", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
    {"clamp", "Clamp", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"expand", "Expand", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"output", "Output", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"drywet", "Dry/Wet", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0, 0, 0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwCompresaturator::AwCompresaturator(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwCompresaturator::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwCompresaturator::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwCompresaturator::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwCompresaturator::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
