// Flinch on its own: hold FS1 to stutter, tap FS2 for the tempo.

#include "app/Chain.h"
#include "effects/flinch/Flinch.h"

const char *const kChainName = "flinch";
CHAIN_ENVELOPE(default);
const char *const kChainSetup[] = {
    "unroute all",  // FS1 stutters here, instead of turning the effects on and off
    "route fs1 flinch.hold",
    "route fs1 led.1",
    "route fs2 tempo.tap",
    "route beat led.2 range 0 1",
    "route knob1 flinch.duty",
    "route knob2 flinch.div",
    "route knob3 flinch.edge",
    "route knob4 flinch.mix",
    nullptr,
};

static Flinch flinch("flinch");

static Module *const kModules[] = {&flinch};

Module *const *Chain_Modules(size_t &count)
{
    count = sizeof(kModules) / sizeof(kModules[0]);
    return kModules;
}

void Chain_Process(float *buf, size_t frames)
{
    flinch.Run(buf, frames);
}
