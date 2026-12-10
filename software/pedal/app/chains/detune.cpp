// Detune (micro-pitch doubling) on its own. Try: set det.cents 25, set det.voices up, set det.delay 0.

#include "app/Chain.h"
#include "effects/detune/Detune.h"

const char *const kChainName = "detune";
CHAIN_ENVELOPE(default);
const char *const kChainSetup[] = {
    "set det.on 0",
    "route fs1 det.on",  // Held = on
    "route knob1 det.cents",
    "route knob2 det.delay",
    "route knob3 det.mix",
    "route knob4 det.window",
    nullptr,
};

static Detune det("det");

static Module *const kModules[] = {&det};

Module *const *Chain_Modules(size_t &count)
{
    count = sizeof(kModules) / sizeof(kModules[0]);
    return kModules;
}

void Chain_Process(float *buf, size_t frames)
{
    det.Run(buf, frames);
}
