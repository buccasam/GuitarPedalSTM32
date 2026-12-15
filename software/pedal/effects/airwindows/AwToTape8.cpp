// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwToTape8.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::ToTape8_ {
#include "airwindows/src/ToTape8/ToTape8.h"
#include "airwindows/src/ToTape8/ToTape8.cpp"
#include "airwindows/src/ToTape8/ToTape8Proc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::ToTape8_::ToTape8;

const ParamDesc kParams[] = {
    {"input", "Input", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"tilt", "Tilt", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"shape", "Shape", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"flutter", "Flutter", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"flutspd", "FlutSpd", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"bias", "Bias", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"headbmp", "HeadBmp", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"headfrq", "HeadFrq", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"output", "Output", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0, 0, 0, 0, 0, 0, 0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwToTape8::AwToTape8(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwToTape8::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwToTape8::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwToTape8::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwToTape8::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
