// envelope: render_example1
// The input envelopes' calibration and shape, made with the web app's Envelope tab (software/tools/web).
// Saving from there replaces this file. A chain starts with it if it has CHAIN_ENVELOPE(render_example1).

#include "app/Envelopes.h"

ENVELOPE(render_example1) = {
    "set env1.on on",
    "set env1.level -15.12",
    "set env1.rearm 6",
    "set env1.source level",
    "set env1.window 5",
    "set env1.reset on",
    "set env1.floor -80",
    "set env1.holdby time",
    "set env1.retrig always",
    "set env1.attack 5",
    "set env1.acurve linear",
    "set env1.peak 1",
    "set env1.hold 40",
    "set env1.holdend 0.895",
    "set env1.hcurve linear",
    "set env1.release 203.3",
    "set env1.rcurve s-curve",
    "set env2.on on",
    "set env2.level -15.52",
    "set env2.rearm 4.703",
    "set env2.source level",
    "set env2.window 5",
    "set env2.reset on",
    "set env2.floor -80",
    "set env2.holdby time",
    "set env2.retrig when-idle",
    "set env2.attack 292.8",
    "set env2.acurve s-curve",
    "set env2.peak 1",
    "set env2.hold 77",
    "set env2.holdend 0.619",
    "set env2.hcurve linear",
    "set env2.release 78.32",
    "set env2.rcurve s-curve",
    nullptr,
};
