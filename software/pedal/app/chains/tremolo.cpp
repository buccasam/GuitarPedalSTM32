// Tremolo on its own. Try: set trem.shape square, set trem.rate 8, set trem.depth 1, or lock it to the tap
// tempo with set trem.sync 1/8 (knob 1 turns the rate only while sync is off).

#include "app/Chain.h"
#include "effects/tremolo/Tremolo.h"

const char *const kChainName = "tremolo";
CHAIN_ENVELOPE(default);
const char *const kChainSetup[] = {
    "set trem.on 0",
    "route fs1 trem.on",  // Held = on
    "route knob1 trem.rate",
    "route knob2 trem.depth",
    "route tog1 trem.shape",  // Left sine, middle triangle, right square
    nullptr,
};

static Tremolo trem("trem");

static Module *const kModules[] = {&trem};

Module *const *Chain_Modules(size_t &count)
{
    count = sizeof(kModules) / sizeof(kModules[0]);
    return kModules;
}

void Chain_Process(float *buf, size_t frames)
{
    trem.Run(buf, frames);
}
