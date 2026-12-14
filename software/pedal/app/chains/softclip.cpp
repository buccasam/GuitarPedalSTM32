// SoftClip on its own. Try: set clip.drive 30, set clip.hardness 1 (soft) .. 10 (hard).

#include "app/Chain.h"
#include "effects/softclip/SoftClip.h"

const char *const kChainName = "softclip";
CHAIN_ENVELOPE(default);
const char *const kChainSetup[] = {
    "set clip.on 0",
    "route fs1 clip.on",  // Held = on
    "route knob1 clip.drive",
    "route knob2 clip.hardness",
    "route knob3 clip.level",
    nullptr,
};

static SoftClip clip("clip");

static Module *const kModules[] = {&clip};

Module *const *Chain_Modules(size_t &count)
{
    count = sizeof(kModules) / sizeof(kModules[0]);
    return kModules;
}

void Chain_Process(float *buf, size_t frames)
{
    clip.Run(buf, frames);
}
