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
#include "lib/Module.h"

extern const char *const kChainName;

// The input envelopes' settings the chain starts with: one of app/envelopes/<name>.cpp (app/Envelopes.h).
// Every chain names one, after kChainName:
//     CHAIN_ENVELOPE(default);
// Its lines run at start-up after the common setup and before kChainSetup.
extern const char *const kChainEnvelopeName;
extern const char *const *const kChainEnvelope;
#define CHAIN_ENVELOPE(name)                         \
    ENVELOPE_DECLARE(name);                          \
    const char *const kChainEnvelopeName = #name; \
    const char *const *const kChainEnvelope = kEnvelope_##name

// Setup commands run at start-up (app/Commands.h), ending with nullptr: starting values that differ from
// the modules' defaults ("set bpf.on 0") and the default routes ("route knob1 lpf.freq"). Every chain
// already has "route fs2 tempo.tap" and "route fs1 led.1".
extern const char *const kChainSetup[];

// The chain's modules, in the order their parameters are listed.
Module *const *Chain_Modules(size_t &count);

// Audio: buf holds the input on entry and must hold the output on return. frames <= kMaxBlockFrames.
void Chain_Process(float *buf, size_t frames);
