// Flinch on its own: hold FS1 to stutter, tap FS2 for the tempo.

#include "app/Chain.h"
#include "effects/flinch/Flinch.h"

const char *const kChainName = "flinch";
const char *const kChainSetup[] = {nullptr};
const char *const kChainFs1Param = "flinch.hold";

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
