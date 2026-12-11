// graph: {"nodes":[{"id":"in","type":"input","x":20,"y":210},{"id":"out","type":"output","x":890,"y":210},{"id":"bpf","type":"effect","x":240,"y":140,"cls":"Bpf","name":"bpf1"},{"id":"hpf","type":"effect","x":240,"y":70,"cls":"Hpf","name":"hpf"},{"id":"lpf","type":"effect","x":240,"y":350,"cls":"Lpf","name":"lpf"},{"id":"softclip","type":"effect","x":430,"y":70,"cls":"SoftClip","name":"softclip_hpf"},{"id":"softclip2","type":"effect","x":430,"y":140,"cls":"SoftClip","name":"softclip_bp1"},{"id":"softclip3","type":"effect","x":430,"y":350,"cls":"SoftClip","name":"softclip_lp"},{"id":"bpf2","type":"effect","x":240,"y":210,"cls":"Bpf","name":"bpf2"},{"id":"bpf3","type":"effect","x":240,"y":280,"cls":"Bpf","name":"bpf3"},{"id":"softclip4","type":"effect","x":430,"y":210,"cls":"SoftClip","name":"softclip_bp2"},{"id":"softclip5","type":"effect","x":430,"y":280,"cls":"SoftClip","name":"softclip_bp3"},{"id":"mixer","type":"mixer","x":670,"y":170,"cls":"Mixer","name":"mixer"}],"wires":[{"from":"in","to":"hpf","port":0},{"from":"in","to":"bpf","port":0},{"from":"in","to":"bpf2","port":0},{"from":"in","to":"bpf3","port":0},{"from":"in","to":"lpf","port":0},{"from":"hpf","to":"softclip","port":0},{"from":"bpf","to":"softclip2","port":0},{"from":"bpf2","to":"softclip4","port":0},{"from":"bpf3","to":"softclip5","port":0},{"from":"softclip","to":"mixer","port":0},{"from":"softclip2","to":"mixer","port":1},{"from":"lpf","to":"softclip3","port":0},{"from":"mixer","to":"out","port":0},{"from":"softclip4","to":"mixer","port":2},{"from":"softclip5","to":"mixer","port":3},{"from":"softclip3","to":"mixer","port":4}],"setup":["bpm 100","set lpf.gain 8.688","unroute all","route 0 fs2 tempo.tap 1 trigger","route 1 fs1 env1.on range 0 1","route 2 env1 lpf.q range 2.341 6.155","route 3 env2 lpf.freq range 278.9 5665.998","route 4 fs1 env2.on range 0 1","mode fs1 latch","mode fs2 momentary","exprange 0 1"],"envelope":"render_example1"}
// Chain 'five_band_clip', made with the chain editor (software/tools/web). Edit it there: saving from the editor
// replaces this file.
//
//   hpf (Hpf) <- in
//   softclip_hpf (SoftClip) <- hpf
//   bpf1 (Bpf) <- in
//   softclip_bp1 (SoftClip) <- bpf1
//   bpf2 (Bpf) <- in
//   softclip_bp2 (SoftClip) <- bpf2
//   bpf3 (Bpf) <- in
//   softclip_bp3 (SoftClip) <- bpf3
//   lpf (Lpf) <- in
//   softclip_lp (SoftClip) <- lpf
//   mixer (Mixer) <- A: softclip_hpf, B: softclip_bp1, C: softclip_bp2, D: softclip_bp3, E: softclip_lp
//   out <- mixer

#include <algorithm>

#include "app/Chain.h"
#include "effects/filters/Filters.h"
#include "effects/softclip/SoftClip.h"
#include "lib/dsp/Mixer.h"

const char *const kChainName = "five_band_clip";
CHAIN_ENVELOPE(render_example1);  // The input envelopes' settings: app/envelopes/render_example1.cpp
const char *const kChainSetup[] = {
    // Default preset 'eq_drive1', set from the web app
    "bpm 100",
    "set lpf.gain 8.688",
    "unroute all",
    "route 0 fs2 tempo.tap 1 trigger",
    "route 1 fs1 env1.on range 0 1",
    "route 2 env1 lpf.q range 2.341 6.155",
    "route 3 env2 lpf.freq range 278.9 5665.998",
    "route 4 fs1 env2.on range 0 1",
    "mode fs1 latch",
    "mode fs2 momentary",
    "exprange 0 1",
    nullptr,
};

static Hpf      hpf("hpf");
static SoftClip softclip_hpf("softclip_hpf");
static Bpf      bpf1("bpf1");
static SoftClip softclip_bp1("softclip_bp1");
static Bpf      bpf2("bpf2");
static SoftClip softclip_bp2("softclip_bp2");
static Bpf      bpf3("bpf3");
static SoftClip softclip_bp3("softclip_bp3");
static Lpf      lpf("lpf");
static SoftClip softclip_lp("softclip_lp");
static Mixer    mixer("mixer", 5);

static Module *const kModules[] = {&hpf, &softclip_hpf, &bpf1, &softclip_bp1, &bpf2, &softclip_bp2, &bpf3, &softclip_bp3, &lpf, &softclip_lp, &mixer};

Module *const *Chain_Modules(size_t &count)
{
    count = sizeof(kModules) / sizeof(kModules[0]);
    return kModules;
}

void Chain_Process(float *buf, size_t frames)
{
    float b0[kMaxBlockFrames], b1[kMaxBlockFrames], b2[kMaxBlockFrames], b3[kMaxBlockFrames], b4[kMaxBlockFrames];
    std::copy_n(buf, frames, b0);
    hpf.Run(b0, frames);
    softclip_hpf.Run(b0, frames);
    std::copy_n(buf, frames, b1);
    bpf1.Run(b1, frames);
    softclip_bp1.Run(b1, frames);
    std::copy_n(buf, frames, b2);
    bpf2.Run(b2, frames);
    softclip_bp2.Run(b2, frames);
    std::copy_n(buf, frames, b3);
    bpf3.Run(b3, frames);
    softclip_bp3.Run(b3, frames);
    std::copy_n(buf, frames, b4);
    lpf.Run(b4, frames);
    softclip_lp.Run(b4, frames);
    { const float *in[] = {b0, b1, b2, b3, b4}; mixer.Process(in, b0, frames); }
    std::copy_n(b0, frames, buf);
}
