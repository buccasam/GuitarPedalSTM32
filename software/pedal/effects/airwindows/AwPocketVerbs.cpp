// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwPocketVerbs.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::PocketVerbs_ {
#include "airwindows/src/PocketVerbs/PocketVerbs.h"
#include "airwindows/src/PocketVerbs/PocketVerbs.cpp"
#include "airwindows/src/PocketVerbs/PocketVerbsProc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::PocketVerbs_::PocketVerbs;

const char *const kTypeLabels[] = {"Chamber", "Spring", "Tiled", "Room", "Stretch", "Zarathu"};
const ParamDesc kParams[] = {
    {"type", "Type", 0.0f, 5.0f, 0.0f, "", Curve::Stepped, kTypeLabels},
    {"size", "Size", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"gating", "Gating", 0.0f, 1.0f, 0.0f, "", Curve::Linear},
    {"drywet", "Dry/Wet", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
};
const unsigned char kSteps[] = {6, 0, 0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwPocketVerbs::AwPocketVerbs(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwPocketVerbs::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwPocketVerbs::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwPocketVerbs::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwPocketVerbs::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
