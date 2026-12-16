// What a chain file provides. Each file in app/chains/ is one build: `make CHAIN=<name>` picks it
// (default: flinch).
//
// A chain file declares its modules as static objects, lists them in Chain_Modules() so their parameters
// are registered, sets its starting values and routes in kChainSetup, and wires the modules together in
// Chain_Process(), using lib/dsp/Blocks.h to split, mix and
// multiply signals. Changing a chain means a reflash; changing its parameters doesn't.
//
// No hardware access: chains also build into the PC render tool.
#pragma once

#include <cstddef>

#include "app/Envelopes.h"
#include "app/ChainPitch.h"
#include "app/Modulation.h"
#include "lib/Module.h"

extern const char *const kChainName;

// The input envelopes' settings the chain starts with: one of app/envelopes/<name>.cpp (app/Envelopes.h).
// Every chain names one, after kChainName:
//     CHAIN_ENVELOPE(default);
// Its lines run at start-up after the common setup and before kChainSetup.
//
// Before including this file, a chain can also set how many LFOs and input envelopes it has (4 and 2 unless it
// says; up to kMaxLfos = 8 and kMaxEnvelopes = 4, lib/mod/ModMatrix.h) and the pitch detector settings it is
// meant to run with (PitchConfig words, tools/pitch/presets.json; none unless it says). Only those LFOs and
// envelopes are built (app/Modulation.h): with 0 envelopes there is no level detector or envelope code at all.
//     #define CHAIN_LFOS 2
//     #define CHAIN_ENVELOPES 1
//     #define CHAIN_PITCH "mode=mono algo=peak low=40 high=88"
// With pitch settings the chain gets a pitch detector (app/ChainPitch.h), for effects that follow the notes
// (Synth); `list` reports them and the web app uses them (the chain editor's CPU budget, the Pitch tab).
#ifndef CHAIN_LFOS
#define CHAIN_LFOS 4
#endif
#ifndef CHAIN_ENVELOPES
#define CHAIN_ENVELOPES 2
#endif
#ifndef CHAIN_PITCH
#define CHAIN_PITCH ""
#endif
extern const char *const kChainEnvelopeName;
extern const char *const *const kChainEnvelope;
extern const char *const kChainPitch;
ChainModulation &Chain_Modulation();  // The chain's LFOs and envelopes
ChainPitch      &Chain_Pitch();       // Its pitch detector, if it declares pitch settings
#define CHAIN_ENVELOPE(name)                                                         \
    ENVELOPE_DECLARE(name);                                                          \
    static ChainModulationOf<CHAIN_LFOS, CHAIN_ENVELOPES> chainModulation_;          \
    ChainModulation &Chain_Modulation() { return chainModulation_; }                 \
    static ChainPitchOf<(sizeof(CHAIN_PITCH) > 1)> chainPitch_;                      \
    ChainPitch &Chain_Pitch() { return chainPitch_; }                                \
    const char *const kChainPitch = CHAIN_PITCH;                                     \
    const char *const kChainEnvelopeName = #name;                                    \
    const char *const *const kChainEnvelope = kEnvelope_##name

// Setup commands run at start-up (app/Commands.h), ending with nullptr: starting values that differ from
// the modules' defaults ("set bpf.on 0") and the default routes ("route knob1 lpf.freq"). Every chain
// already has FS1 turning the effects on and off (chain.on, shown by LED 1) and FS2 tapping the tempo (LED 2 flashes
// to it); "unroute all" first drops those.
extern const char *const kChainSetup[];

// The chain's modules, in the order their parameters are listed.
Module *const *Chain_Modules(size_t &count);

// Audio: buf holds the input on entry and must hold the output on return. frames <= kMaxBlockFrames.
void Chain_Process(float *buf, size_t frames);
