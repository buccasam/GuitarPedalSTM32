// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwWeight.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::Weight_ {
#include "airwindows/src/Weight/Weight.h"
#include "airwindows/src/Weight/Weight.cpp"
#include "airwindows/src/Weight/WeightProc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::Weight_::Weight;

const ParamDesc kParams[] = {
    {"freq", "Freq", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"weight", "Weight", 0.0f, 1.0f, 0.0f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwWeight::AwWeight(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwWeight::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwWeight::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwWeight::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwWeight::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
