// The three filters in series: high-pass -> band-pass -> low-pass. The band-pass starts off.
// Try: set lpf.freq 800, set lpf.q 4, set lpf.slope 48dB, set bpf.on 1.

#include "app/Chain.h"
#include "effects/filters/Filters.h"

const char *const kChainName = "filters";
const char *const kChainSetup[] = {"bpf.on 0", nullptr};
const char *const kChainFs1Param = nullptr;

static Hpf hpf("hpf");
static Bpf bpf("bpf");
static Lpf lpf("lpf");

static Module *const kModules[] = {&hpf, &bpf, &lpf};

Module *const *Chain_Modules(size_t &count)
{
    count = sizeof(kModules) / sizeof(kModules[0]);
    return kModules;
}

void Chain_Process(float *buf, size_t frames)
{
    hpf.Run(buf, frames);
    bpf.Run(buf, frames);
    lpf.Run(buf, frames);
}
