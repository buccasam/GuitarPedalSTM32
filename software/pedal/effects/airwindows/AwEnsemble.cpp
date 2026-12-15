// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwEnsemble.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::Ensemble_ {
#include "airwindows/src/Ensemble/Ensemble.h"
#include "airwindows/src/Ensemble/Ensemble.cpp"
#include "airwindows/src/Ensemble/EnsembleProc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::Ensemble_::Ensemble;

const ParamDesc kParams[] = {
    {"ensemble", "Ensemble", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"fullness", "Fullness", 0.0f, 1.0f, 0.0f, "", Curve::Linear},
    {"brighten", "Brighten", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
    {"drywet", "Dry/Wet", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0, 0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwEnsemble::AwEnsemble(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwEnsemble::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwEnsemble::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwEnsemble::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwEnsemble::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
