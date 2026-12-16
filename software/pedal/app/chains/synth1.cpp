// graph: {"nodes":[{"id":"in","type":"input","x":10,"y":120},{"id":"out","type":"output","x":980,"y":290},{"id":"synth","type":"source","x":70,"y":250,"cls":"Synth","name":"synth"},{"id":"mixer","type":"mixer","x":630,"y":160,"cls":"Mixer","name":"mixer"},{"id":"lpf","type":"effect","x":260,"y":410,"cls":"Lpf","name":"lpf"},{"id":"flanger","type":"effect","x":380,"y":240,"cls":"Flanger","name":"flanger"}],"wires":[{"from":"in","to":"mixer","port":0},{"from":"mixer","to":"out","port":0},{"from":"synth","to":"lpf","port":0},{"from":"lpf","to":"flanger","port":0},{"from":"flanger","to":"mixer","port":1}],"setup":[],"envelope":"default","lfos":4,"envelopes":2,"pitch":"mode=mono algo=peak low=40 high=88 pick=lowest steady=3 hop=5"}
// Chain 'synth1', made with the chain editor (software/tools/web). Edit it there: saving from the editor
// replaces this file.
//
//   synth (Synth) <- -
//   lpf (Lpf) <- synth
//   flanger (Flanger) <- lpf
//   mixer (Mixer) <- A: in, B: flanger
//   out <- mixer

#define CHAIN_LFOS 4       // LFOs lfoA... (up to 8)
#define CHAIN_ENVELOPES 2  // Input envelopes env1... (up to 4)
#define CHAIN_PITCH "mode=mono algo=peak low=40 high=88 pick=lowest steady=3 hop=5"  // The pitch detector's settings (a Synth follows it)

#include <algorithm>

#include "app/Chain.h"
#include "effects/filters/Filters.h"
#include "effects/flanger/Flanger.h"
#include "effects/synth/Synth.h"
#include "lib/dsp/Mixer.h"

const char *const kChainName = "synth1";
CHAIN_ENVELOPE(default);  // The input envelopes' settings: app/envelopes/default.cpp
const char *const kChainSetup[] = {
    nullptr,
};

static Synth   synth("synth");
static Lpf     lpf("lpf");
static Flanger flanger("flanger");
static Mixer   mixer("mixer");

static Module *const kModules[] = {&synth, &lpf, &flanger, &mixer};

Module *const *Chain_Modules(size_t &count)
{
    count = sizeof(kModules) / sizeof(kModules[0]);
    return kModules;
}

void Chain_Process(float *buf, size_t frames)
{
    float b0[kMaxBlockFrames];
    synth.Process(b0, frames);
    lpf.Run(b0, frames);
    flanger.Run(b0, frames);
    mixer.Process(buf, b0, buf, frames);
}
