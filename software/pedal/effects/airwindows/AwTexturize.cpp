// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwTexturize.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::Texturize_ {
#include "airwindows/src/Texturize/Texturize.h"
#include "airwindows/src/Texturize/Texturize.cpp"
#include "airwindows/src/Texturize/TexturizeProc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::Texturize_::Texturize;

const ParamDesc kParams[] = {
    {"bright", "Bright", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"punchy", "Punchy", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"drywet", "Dry/Wet", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwTexturize::AwTexturize(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwTexturize::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwTexturize::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwTexturize::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwTexturize::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
