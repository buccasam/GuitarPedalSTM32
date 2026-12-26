// Bass Poly Saw on its own: every note of a double stop or chord on the bass becomes a saw, with no pitch detection
// (effects/basssynth/BassPolySaw.h). Try: set ps.octave -1, set ps.start none.

#include "app/Chain.h"
#include "effects/basssynth/BassPolySaw.h"

const char *const kChainName = "bass_poly";
CHAIN_ENVELOPE(default);
const char *const kChainSetup[] = {
    "route knob1 ps.floor",
    "route knob2 ps.tone",
    "route knob3 ps.dry",
    "route knob6 ps.level",
    nullptr,
};

static BassPolySaw ps("ps");

static Module *const kModules[] = {&ps};

Module *const *Chain_Modules(size_t &count)
{
    count = sizeof(kModules) / sizeof(kModules[0]);
    return kModules;
}

void Chain_Process(float *buf, size_t frames)
{
    ps.Run(buf, frames);
}
