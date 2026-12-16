// graph: {"nodes":[{"id":"in","type":"input","x":40,"y":190},{"id":"out","type":"output","x":920,"y":210},{"id":"chorus","type":"effect","x":470,"y":100,"cls":"Chorus","name":"chorus"},{"id":"detune","type":"effect","x":470,"y":290,"cls":"Detune","name":"detune"},{"id":"flanger","type":"effect","x":470,"y":190,"cls":"Flanger","name":"flanger"},{"id":"mixer","type":"mixer","x":710,"y":160,"cls":"Mixer","name":"mixer"},{"id":"softclip","type":"effect","x":250,"y":190,"cls":"SoftClip","name":"softclip"}],"wires":[{"from":"mixer","to":"out","port":0},{"from":"chorus","to":"mixer","port":0},{"from":"flanger","to":"mixer","port":1},{"from":"detune","to":"mixer","port":2},{"from":"in","to":"softclip","port":0},{"from":"softclip","to":"chorus","port":0},{"from":"softclip","to":"flanger","port":0},{"from":"softclip","to":"detune","port":0}],"setup":["bpm 201.1","set softclip.mix 0.812","set softclip.drive 20.144","set softclip.hardness 2.909","set softclip.level -21.46","set chorus.rate 0.125","set chorus.sync 1","set chorus.depth 1","set chorus.delay 30","set chorus.voices 3","set flanger.sync 2","set flanger.depth 1","set flanger.delay 8.06","set flanger.feedback 0.424","set detune.cents 6.7","set detune.delay 9.2","set detune.window 80","set mixer.gainA 0.001","set mixer.gainB 0.001","set mixer.gainC 0.294","set mixer.master 8","set led.1 1","unroute all","route 0 fs2 tempo.tap 1 trigger","route 1 knob1 mixer.gainA 1 abs","route 2 knob2 mixer.gainB 1 abs","route 3 knob3 mixer.gainC 1 abs","route 4 fs1 chorus.on 1 trigger","route 5 fs1 flanger.on trigger 1 0","route 6 fs1 detune.on 1 trigger","route 7 fs1 led.1 trigger 1 0","route 8 fs1 mixer.master trigger 0 8","route 9 fs1 softclip.on 1 trigger","route 10 knob4 softclip.mix 1 abs","route 11 knob5 softclip.drive 1 abs","route 12 knob6 softclip.hardness 1 abs","longpress 1.5","doubletap 0.4","exprange 0 1"],"envelope":"default"}
// Chain 'parallel_mod', made with the chain editor (software/tools/web). Edit it there: saving from the editor
// replaces this file.
//
//   softclip (SoftClip) <- in
//   chorus (Chorus) <- softclip
//   flanger (Flanger) <- softclip
//   detune (Detune) <- softclip
//   mixer (Mixer) <- A: chorus, B: flanger, C: detune
//   out <- mixer

#include <algorithm>

#include "app/Chain.h"
#include "effects/chorus/Chorus.h"
#include "effects/detune/Detune.h"
#include "effects/flanger/Flanger.h"
#include "effects/softclip/SoftClip.h"
#include "lib/dsp/Mixer.h"

const char *const kChainName = "parallel_mod";
CHAIN_ENVELOPE(default);  // The input envelopes' settings: app/envelopes/default.cpp
const char *const kChainSetup[] = {
    // Default preset 'parallel_mod1', set from the web app
    "bpm 201.1",
    "set softclip.mix 0.812",
    "set softclip.drive 20.144",
    "set softclip.hardness 2.909",
    "set softclip.level -21.46",
    "set chorus.rate 0.125",
    "set chorus.sync 1",
    "set chorus.depth 1",
    "set chorus.delay 30",
    "set chorus.voices 3",
    "set flanger.sync 2",
    "set flanger.depth 1",
    "set flanger.delay 8.06",
    "set flanger.feedback 0.424",
    "set detune.cents 6.7",
    "set detune.delay 9.2",
    "set detune.window 80",
    "set mixer.gainA 0.001",
    "set mixer.gainB 0.001",
    "set mixer.gainC 0.294",
    "set mixer.master 8",
    "set led.1 1",
    "unroute all",
    "route 0 fs2 tempo.tap 1 trigger",
    "route 1 knob1 mixer.gainA 1 abs",
    "route 2 knob2 mixer.gainB 1 abs",
    "route 3 knob3 mixer.gainC 1 abs",
    "route 4 fs1 chorus.on 1 trigger",
    "route 5 fs1 flanger.on trigger 1 0",
    "route 6 fs1 detune.on 1 trigger",
    "route 7 fs1 led.1 trigger 1 0",
    "route 8 fs1 mixer.master trigger 0 8",
    "route 9 fs1 softclip.on 1 trigger",
    "route 10 knob4 softclip.mix 1 abs",
    "route 11 knob5 softclip.drive 1 abs",
    "route 12 knob6 softclip.hardness 1 abs",
    "longpress 1.5",
    "doubletap 0.4",
    "exprange 0 1",
    nullptr,
};

static SoftClip softclip("softclip");
static Chorus   chorus("chorus");
static Flanger  flanger("flanger");
static Detune   detune("detune");
static Mixer    mixer("mixer", 3);

static Module *const kModules[] = {&softclip, &chorus, &flanger, &detune, &mixer};

Module *const *Chain_Modules(size_t &count)
{
    count = sizeof(kModules) / sizeof(kModules[0]);
    return kModules;
}

void Chain_Process(float *buf, size_t frames)
{
    float b0[kMaxBlockFrames], b1[kMaxBlockFrames], b2[kMaxBlockFrames];
    softclip.Run(buf, frames);
    std::copy_n(buf, frames, b0);
    chorus.Run(b0, frames);
    std::copy_n(buf, frames, b1);
    flanger.Run(b1, frames);
    std::copy_n(buf, frames, b2);
    detune.Run(b2, frames);
    { const float *in[] = {b0, b1, b2}; mixer.Process(in, b0, frames); }
    std::copy_n(b0, frames, buf);
}
