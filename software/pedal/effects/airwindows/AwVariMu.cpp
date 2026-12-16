// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwVariMu.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::VariMu_ {
#include "airwindows/src/VariMu/VariMu.h"
#include "airwindows/src/VariMu/VariMu.cpp"
#include "airwindows/src/VariMu/VariMuProc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::VariMu_::VariMu;

const ParamDesc kParams[] = {
    {"intensty", "Intensty", 0.0f, 1.0f, 0.7f, "", Curve::Linear},
    {"speed", "Speed", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"output", "Output", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
    {"drywet", "Dry/Wet", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0, 0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwVariMu::AwVariMu(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwVariMu::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwVariMu::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwVariMu::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwVariMu::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
