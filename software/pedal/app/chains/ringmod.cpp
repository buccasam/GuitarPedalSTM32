// Ring modulator: the guitar multiplied by an oscillator, blended with the dry signal.
//
//   in --+-------------------------- A --+
//        |                               Mixer -- out
//        +-- x carrier oscillator --- B --+
//
// Starts fully wet. Try: set carrier.freq 80 (wobbly) .. 1500 (metallic), set blend.gainA 0 (add dry).

#include "app/Chain.h"
#include "effects/oscillator/Oscillator.h"
#include "lib/dsp/Blocks.h"
#include "lib/dsp/Mixer.h"

const char *const kChainName = "ringmod";
CHAIN_ENVELOPE(default);
const char *const kChainSetup[] = {
    "set carrier.freq 320",
    "set blend.gainA -60",  // Dry off
    "route knob1 carrier.freq",
    "route knob2 carrier.shape",
    "route knob3 blend.gainA",  // Dry
    "route knob4 blend.gainB",  // Wet
    nullptr,
};

static Oscillator carrier("carrier");
static Mixer      blend("blend");

static Module *const kModules[] = {&carrier, &blend};

Module *const *Chain_Modules(size_t &count)
{
    count = sizeof(kModules) / sizeof(kModules[0]);
    return kModules;
}

void Chain_Process(float *buf, size_t frames)
{
    float wet[kMaxBlockFrames], car[kMaxBlockFrames];
    Split(buf, buf, wet, frames);      // buf stays dry
    carrier.Process(car, frames);
    Multiply(wet, car, wet, frames);   // Ring mod
    blend.Process(buf, wet, buf, frames);
}
