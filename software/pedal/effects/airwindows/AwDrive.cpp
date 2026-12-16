// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwDrive.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::Drive_ {
#include "airwindows/src/Drive/Drive.h"
#include "airwindows/src/Drive/Drive.cpp"
#include "airwindows/src/Drive/DriveProc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::Drive_::Drive;

const ParamDesc kParams[] = {
    {"drive", "Drive", 0.0f, 1.0f, 0.9f, "", Curve::Linear},
    {"highpass", "Highpass", 0.0f, 1.0f, 0.0f, "", Curve::Linear},
    {"outlevel", "Out Level", 0.0f, 1.0f, 0.15f, "", Curve::Linear},
    {"drywet", "Dry/Wet", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0, 0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwDrive::AwDrive(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwDrive::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwDrive::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwDrive::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwDrive::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
