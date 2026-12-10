// Chorus on its own. Try: set chorus.rate 3, set chorus.depth 1, set chorus.voices 3.

#include "app/Chain.h"
#include "effects/chorus/Chorus.h"

const char *const kChainName = "chorus";
CHAIN_ENVELOPE(default);
const char *const kChainSetup[] = {
    "set chorus.on 0",
    "route fs1 chorus.on",  // Held = on
    "route knob1 chorus.rate",
    "route knob2 chorus.depth",
    "route knob3 chorus.delay",
    "route knob4 chorus.mix",
    "route tog1 chorus.voices",  // Left 1 voice, middle 2, right 3
    nullptr,
};

static Chorus chorus("chorus");

static Module *const kModules[] = {&chorus};

Module *const *Chain_Modules(size_t &count)
{
    count = sizeof(kModules) / sizeof(kModules[0]);
    return kModules;
}

void Chain_Process(float *buf, size_t frames)
{
    chorus.Run(buf, frames);
}
