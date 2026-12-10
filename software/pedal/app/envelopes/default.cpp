// envelope: default
// The detector's and envelopes' own defaults (lib/mod/Detector.cpp, lib/mod/Envelope.cpp), written out.
// Edit with the web app's Envelope tab: saving from there replaces this file.

#include "app/Envelopes.h"

ENVELOPE(default) = {
    "set detect.window 5",
    "set detect.reset on",
    "set detect.floor -80",
    "set env1.on on",
    "set env1.level -40",
    "set env1.rearm 6",
    "set env1.mode shot",
    "set env1.retrig always",
    "set env1.attack 5",
    "set env1.acurve linear",
    "set env1.peak 1",
    "set env1.hold 30",
    "set env1.holdend 1",
    "set env1.hcurve linear",
    "set env1.release 300",
    "set env1.rcurve fast",
    "set env2.on on",
    "set env2.level -40",
    "set env2.rearm 6",
    "set env2.mode shot",
    "set env2.retrig always",
    "set env2.attack 5",
    "set env2.acurve linear",
    "set env2.peak 1",
    "set env2.hold 30",
    "set env2.holdend 1",
    "set env2.hcurve linear",
    "set env2.release 300",
    "set env2.rcurve fast",
    nullptr,
};
