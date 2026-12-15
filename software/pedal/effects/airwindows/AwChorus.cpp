// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwChorus.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::Chorus_ {
#include "airwindows/src/Chorus/Chorus.h"
#include "airwindows/src/Chorus/Chorus.cpp"
#include "airwindows/src/Chorus/ChorusProc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::Chorus_::Chorus;

const ParamDesc kParams[] = {
    {"speed", "Speed", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"range", "Range", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"drywet", "Dry/Wet", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwChorus::AwChorus(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwChorus::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwChorus::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwChorus::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwChorus::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
