// Rectifier on its own: full-wave octave-up fuzz, or octave down with set rect.octave down. On from the
// start, with nothing routed to the knobs, switches or toggles: route what you want from the web app.
// rect.pre sets how clean the octave is: just below the notes you play is cleanest. Try:
// set rect.round 0 for the raw, buzzier flip, or set rect.bias 0.1 to let some of the original pitch through.

#include "app/Chain.h"
#include "effects/rectifier/Rectifier.h"

const char *const kChainName = "rectifier";
CHAIN_ENVELOPE(default);
const char *const kChainSetup[] = {
    nullptr,
};

static Rectifier rect("rect");

static Module *const kModules[] = {&rect};

Module *const *Chain_Modules(size_t &count)
{
    count = sizeof(kModules) / sizeof(kModules[0]);
    return kModules;
}

void Chain_Process(float *buf, size_t frames)
{
    rect.Run(buf, frames);
}
