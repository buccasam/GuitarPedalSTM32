// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwMojo.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::Mojo_ {
#include "airwindows/src/Mojo/Mojo.h"
#include "airwindows/src/Mojo/Mojo.cpp"
#include "airwindows/src/Mojo/MojoProc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::Mojo_::Mojo;

const ParamDesc kParams[] = {
    {"input", "Input", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwMojo::AwMojo(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwMojo::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwMojo::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwMojo::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwMojo::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
