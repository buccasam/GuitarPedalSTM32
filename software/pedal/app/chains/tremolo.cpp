// Tremolo on its own. Try: set trem.shape square, set trem.rate 8, set trem.depth 1.

#include "app/Chain.h"
#include "effects/tremolo/Tremolo.h"

const char *const kChainName = "tremolo";
const char *const kChainSetup[] = {"trem.on 0", nullptr};  // Off until FS1 is pressed
const char *const kChainFs1Param = "trem.on";  // FS1 held = on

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
