// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwBitGlitter.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::BitGlitter_ {
#include "airwindows/src/BitGlitter/BitGlitter.h"
#include "airwindows/src/BitGlitter/BitGlitter.cpp"
#include "airwindows/src/BitGlitter/BitGlitterProc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::BitGlitter_::BitGlitter;

const ParamDesc kParams[] = {
    {"input", "Input", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"glitter", "Glitter", 0.0f, 1.0f, 0.4f, "", Curve::Linear},
    {"output", "Output", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"drywet", "Dry/Wet", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0, 0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwBitGlitter::AwBitGlitter(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwBitGlitter::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwBitGlitter::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwBitGlitter::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwBitGlitter::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
