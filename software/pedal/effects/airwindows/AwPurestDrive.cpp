// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwPurestDrive.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::PurestDrive_ {
#include "airwindows/src/PurestDrive/PurestDrive.h"
#include "airwindows/src/PurestDrive/PurestDrive.cpp"
#include "airwindows/src/PurestDrive/PurestDriveProc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::PurestDrive_::PurestDrive;

const ParamDesc kParams[] = {
    {"drive", "Drive", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwPurestDrive::AwPurestDrive(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwPurestDrive::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwPurestDrive::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwPurestDrive::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwPurestDrive::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
