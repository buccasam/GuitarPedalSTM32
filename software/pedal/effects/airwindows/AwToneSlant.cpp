// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwToneSlant.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::ToneSlant_ {
#include "airwindows/src/ToneSlant/ToneSlant.h"
#include "airwindows/src/ToneSlant/ToneSlant.cpp"
#include "airwindows/src/ToneSlant/ToneSlantProc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::ToneSlant_::ToneSlant;

const ParamDesc kParams[] = {
    {"voicing", "Voicing", 0.0f, 1.0f, 0.4f, "", Curve::Linear},
    {"highs", "Highs", 0.0f, 1.0f, 0.0f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwToneSlant::AwToneSlant(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwToneSlant::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwToneSlant::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwToneSlant::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwToneSlant::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
