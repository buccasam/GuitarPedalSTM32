// Every simple effect in series, all off at start, to try combinations from the UART console:
//
//   clip -> trem -> hpf -> bpf -> lpf
//
// Turn one on with "set clip.on 1", then adjust it with "set clip.drive 24", etc. "list" shows them all.

#include "app/Chain.h"
#include "effects/filters/Filters.h"
#include "effects/softclip/SoftClip.h"
#include "effects/tremolo/Tremolo.h"

const char *const kChainName = "playground";
const char *const kChainSetup[] = {
    "clip.on 0", "trem.on 0", "hpf.on 0", "bpf.on 0", "lpf.on 0", nullptr,
};
const char *const kChainFs1Param = nullptr;

static SoftClip clip("clip");
static Tremolo  trem("trem");
static Hpf      hpf("hpf");
static Bpf      bpf("bpf");
static Lpf      lpf("lpf");

static Module *const kModules[] = {&clip, &trem, &hpf, &bpf, &lpf};

Module *const *Chain_Modules(size_t &count)
{
    count = sizeof(kModules) / sizeof(kModules[0]);
    return kModules;
}

void Chain_Process(float *buf, size_t frames)
{
    clip.Run(buf, frames);
    trem.Run(buf, frames);
    hpf.Run(buf, frames);
    bpf.Run(buf, frames);
    lpf.Run(buf, frames);
}
