// Flinch on its own: hold FS1 to stutter, tap FS2 for the tempo.

#include "app/Chain.h"
#include "effects/flinch/Flinch.h"

const char *const kChainName = "flinch";
CHAIN_ENVELOPE(default);
const char *const kChainSetup[] = {
    "route fs1 flinch.hold",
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
