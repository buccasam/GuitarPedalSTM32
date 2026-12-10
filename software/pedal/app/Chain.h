// What a chain file provides. Each file in app/chains/ is one build: `make CHAIN=<name>` picks it
// (default: flinch).
//
// A chain file declares its modules as static objects, lists them in Chain_Modules() so their parameters
// are registered, and wires them together in Chain_Process(), using lib/dsp/Blocks.h to split, mix and
// multiply signals. Changing a chain means a reflash; changing its parameters doesn't.
//
// No hardware access: chains also build into the PC render tool.
#pragma once

#include <cstddef>

#include "lib/Module.h"

extern const char *const kChainName;

// Starting values that differ from the modules' defaults, as "<id> <value>" lines (same format as the
// UART `set` command), ending with nullptr.
extern const char *const kChainSetup[];

// Parameter driven by footswitch 1 (held = 1), or nullptr. Replaced by the mod matrix in roadmap step 4.
extern const char *const kChainFs1Param;

// The chain's modules, in the order their parameters are listed.
Module *const *Chain_Modules(size_t &count);

// Audio: buf holds the input on entry and must hold the output on return. frames <= kMaxBlockFrames.
void Chain_Process(float *buf, size_t frames);
