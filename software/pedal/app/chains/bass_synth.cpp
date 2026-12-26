// Bass Synth on its own: the bass becomes a saw (or square) synth bass that seems to start the moment the string is
// plucked (effects/basssynth/BassSynth.h). Try: set bs.octave -1 for a synth an octave down, set bs.start square
// (or fuzz, dry, none) for other start sounds, set bs.wave square.

#include "app/Chain.h"
#include "effects/basssynth/BassSynth.h"

const char *const kChainName = "bass_synth";
CHAIN_ENVELOPE(default);
const char *const kChainSetup[] = {
    "route knob1 bs.tone",
    "route knob2 bs.sub",
    "route knob3 bs.dry",
    "route knob4 bs.morph",
    "route knob5 bs.glide",
    "route knob6 bs.level",
    nullptr,
};

static BassSynth bs("bs");

static Module *const kModules[] = {&bs};

Module *const *Chain_Modules(size_t &count)
{
    count = sizeof(kModules) / sizeof(kModules[0]);
    return kModules;
}

void Chain_Process(float *buf, size_t frames)
{
    bs.Run(buf, frames);
}
