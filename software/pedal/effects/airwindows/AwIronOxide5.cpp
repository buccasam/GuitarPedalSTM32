// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwIronOxide5.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::IronOxide5_ {
#include "airwindows/src/IronOxide5/IronOxide5.h"
#include "airwindows/src/IronOxide5/IronOxide5.cpp"
#include "airwindows/src/IronOxide5/IronOxide5Proc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::IronOxide5_::IronOxide5;

const ParamDesc kParams[] = {
    {"inputtrim", "Input Trim", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"tapehigh", "Tape High", 0.0f, 1.0f, 0.562341325190349f, "", Curve::Linear},
    {"tapelow", "Tape Low", 0.0f, 1.0f, 0.562341325190349f, "", Curve::Linear},
    {"flutter", "Flutter", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"noise", "Noise", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"outputtrim", "Output Trim", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"invdrywet", "Inv/Dry/Wet", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0, 0, 0, 0, 0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwIronOxide5::AwIronOxide5(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwIronOxide5::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwIronOxide5::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwIronOxide5::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwIronOxide5::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
