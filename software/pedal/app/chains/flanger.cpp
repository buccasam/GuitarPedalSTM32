// Flanger on its own. Try: set flanger.feedback -0.9, set flanger.rate 0.1, set flanger.delay 1.

#include "app/Chain.h"
#include "effects/flanger/Flanger.h"

const char *const kChainName = "flanger";
CHAIN_ENVELOPE(default);
const char *const kChainSetup[] = {
    "set flanger.on 0",
    "route fs1 flanger.on",  // Held = on
    "route knob1 flanger.rate",
    "route knob2 flanger.depth",
    "route knob3 flanger.delay",
    "route knob4 flanger.feedback",
    "route knob5 flanger.mix",
    nullptr,
};

static Flanger flanger("flanger");

static Module *const kModules[] = {&flanger};

Module *const *Chain_Modules(size_t &count)
{
    count = sizeof(kModules) / sizeof(kModules[0]);
    return kModules;
}

void Chain_Process(float *buf, size_t frames)
{
    flanger.Run(buf, frames);
}
