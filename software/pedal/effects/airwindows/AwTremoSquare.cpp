// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/AwTremoSquare.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::TremoSquare_ {
#include "airwindows/src/TremoSquare/TremoSquare.h"
#include "airwindows/src/TremoSquare/TremoSquare.cpp"
#include "airwindows/src/TremoSquare/TremoSquareProc.cpp"
}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {

using Plugin = airwindows::TremoSquare_::TremoSquare;

const ParamDesc kParams[] = {
    {"freq", "Freq", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"drywet", "Dry/Wet", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
};
const unsigned char kSteps[] = {0, 0};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}  // namespace

AwTremoSquare::AwTremoSquare(const char *name) : Effect(name)
{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}

const ParamDesc *AwTremoSquare::Params(size_t &count) const
{
    count = kCount;
    return kParams;
}

void AwTremoSquare::Init(float sampleRate) { AirwindowsInit<Plugin>(plugin_, sampleRate); }

void AwTremoSquare::Update(const float *p, const Context &) { AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }

void AwTremoSquare::Process(float *buf, size_t frames) { AirwindowsProcess<Plugin>(plugin_, buf, frames); }
