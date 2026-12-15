// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwMatrixVerb.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::MatrixVerb_ {
#include "airwindows/src/MatrixVerb/MatrixVerb.h"
#include "airwindows/src/MatrixVerb/MatrixVerb.cpp"
#include "airwindows/src/MatrixVerb/MatrixVerbProc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::MatrixVerb_::MatrixVerb;

const ParamDesc kParams[] = {
    {"filter", "Filter", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
    {"damping", "Damping", 0.0f, 1.0f, 0.0f, "", Curve::Linear},
    {"speed", "Speed", 0.0f, 1.0f, 0.0f, "", Curve::Linear},
    {"vibrato", "Vibrato", 0.0f, 1.0f, 0.0f, "", Curve::Linear},
    {"rmsize", "RmSize", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"flavor", "Flavor", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"drywet", "Dry/Wet", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0, 0, 0, 0, 0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwMatrixVerb::AwMatrixVerb(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwMatrixVerb::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwMatrixVerb::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwMatrixVerb::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwMatrixVerb::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
