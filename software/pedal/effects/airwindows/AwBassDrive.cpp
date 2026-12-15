// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwBassDrive.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::BassDrive_ {
#include "airwindows/src/BassDrive/BassDrive.h"
#include "airwindows/src/BassDrive/BassDrive.cpp"
#include "airwindows/src/BassDrive/BassDriveProc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::BassDrive_::BassDrive;

const ParamDesc kParams[] = {
    {"presnce", "Presnce", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"high", "High", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"mid", "Mid", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"low", "Low", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"drive", "Drive", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0, 0, 0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwBassDrive::AwBassDrive(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwBassDrive::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwBassDrive::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwBassDrive::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwBassDrive::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
