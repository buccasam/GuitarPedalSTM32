// The three filters in series: high-pass -> band-pass -> low-pass. The band-pass starts off.
// Try: set lpf.freq 800, set lpf.q 4, set lpf.slope 48dB, set bpf.on 1.

#include "app/Chain.h"
#include "effects/filters/Filters.h"

const char *const kChainName = "filters";
CHAIN_ENVELOPE(default);
const char *const kChainSetup[] = {
    "set bpf.on 0",
    "route knob1 lpf.freq",
    "route knob2 lpf.q",
    "route knob3 hpf.freq",
    "route knob4 hpf.q",
    "route tog1 lpf.slope",  // Left 12, middle 36, right 48 dB/oct
    nullptr,
};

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
