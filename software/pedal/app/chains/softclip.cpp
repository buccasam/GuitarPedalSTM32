// SoftClip on its own. Try: set clip.drive 30, set clip.hardness 1 (soft) .. 10 (hard).

#include "app/Chain.h"
#include "effects/softclip/SoftClip.h"

const char *const kChainName = "softclip";
const char *const kChainSetup[] = {"clip.on 0", nullptr};  // Off until FS1 is pressed
const char *const kChainFs1Param = "clip.on";  // FS1 held = on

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
