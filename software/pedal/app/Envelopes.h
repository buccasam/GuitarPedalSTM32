// Envelope files: the input envelopes' calibration and shape, kept apart from the chains and presets.
//
// Each file in app/envelopes/ is one set of settings for the envelopes (env1.* ...: each one's trigger, its
// level detector's window, floor and reset, hold, retrigger, attack/hold/release and their curves; see
// lib/mod/Envelope.h), as setup commands:
//
//     ENVELOPE(strat_bridge) = {
//         "set env1.window 5",
//         "set env1.level -32",
//         ...
//         nullptr,
//     };
//
// A chain picks one with CHAIN_ENVELOPE(<name>) (app/Chain.h); its lines run at start-up after the common
// setup and before the chain's own kChainSetup. The web app's Envelope tab writes these files. Every
// envelope file is compiled into every build; the linker drops the ones a chain doesn't use.
//
// Routes from the envelopes (route env1 lpf.freq range 300 3000) aren't here: they name the chain's
// parameters, so they belong to the chain's setup and to presets.
#pragma once

#define ENVELOPE_DECLARE(name) extern const char *const kEnvelope_##name[]
#define ENVELOPE(name)       \
    ENVELOPE_DECLARE(name); \
    const char *const kEnvelope_##name[]
