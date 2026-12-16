// graph: {"nodes":[{"id":"in","type":"input","x":40,"y":200},{"id":"rect","type":"effect","cls":"Rectifier","name":"octup","x":550,"y":80},{"id":"out","type":"output","x":960,"y":180},{"id":"rectifie","type":"effect","x":540,"y":180,"cls":"Rectifier","name":"octdown"},{"id":"softclip","type":"effect","x":300,"y":190,"cls":"SoftClip","name":"softclip"},{"id":"mixer","type":"mixer","x":750,"y":150,"cls":"Mixer","name":"mixer"}],"wires":[{"from":"in","to":"softclip","port":0},{"from":"softclip","to":"rect","port":0},{"from":"softclip","to":"rectifie","port":0},{"from":"rect","to":"mixer","port":0},{"from":"rectifie","to":"mixer","port":1},{"from":"mixer","to":"out","port":0}],"setup":[],"envelope":"default"}
// Chain 'rectifier2', made with the chain editor (software/tools/web). Edit it there: saving from the editor
// replaces this file.
//
//   softclip (SoftClip) <- in
//   octup (Rectifier) <- softclip
//   octdown (Rectifier) <- softclip
//   mixer (Mixer) <- A: octup, B: octdown
//   out <- mixer

#include <algorithm>

#include "app/Chain.h"
#include "effects/rectifier/Rectifier.h"
#include "effects/softclip/SoftClip.h"
#include "lib/dsp/Mixer.h"

const char *const kChainName = "rectifier2";
CHAIN_ENVELOPE(default);  // The input envelopes' settings: app/envelopes/default.cpp
const char *const kChainSetup[] = {
    nullptr,
};

static SoftClip  softclip("softclip");
static Rectifier octup("octup");
static Rectifier octdown("octdown");
static Mixer     mixer("mixer");

static Module *const kModules[] = {&softclip, &octup, &octdown, &mixer};

Module *const *Chain_Modules(size_t &count)
{
    count = sizeof(kModules) / sizeof(kModules[0]);
    return kModules;
}

void Chain_Process(float *buf, size_t frames)
{
    float b0[kMaxBlockFrames], b1[kMaxBlockFrames];
    softclip.Run(buf, frames);
    std::copy_n(buf, frames, b0);
    octup.Run(b0, frames);
    std::copy_n(buf, frames, b1);
    octdown.Run(b1, frames);
    mixer.Process(b0, b1, b0, frames);
    std::copy_n(b0, frames, buf);
}
