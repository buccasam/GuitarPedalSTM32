// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwChorusEnsemble.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::ChorusEnsemble_ {
#include "airwindows/src/ChorusEnsemble/ChorusEnsemble.h"
#include "airwindows/src/ChorusEnsemble/ChorusEnsemble.cpp"
#include "airwindows/src/ChorusEnsemble/ChorusEnsembleProc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::ChorusEnsemble_::ChorusEnsemble;

const ParamDesc kParams[] = {
    {"speed", "Speed", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"range", "Range", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"drywet", "Dry/Wet", 0.0f, 1.0f, 0.8f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwChorusEnsemble::AwChorusEnsemble(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwChorusEnsemble::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwChorusEnsemble::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwChorusEnsemble::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwChorusEnsemble::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
