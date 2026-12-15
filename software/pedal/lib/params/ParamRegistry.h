// Every parameter of every module in the chain.
//
// Each parameter has two values:
//   base       what was set: by a command, a preset, or a knob (an `abs` route in the mod matrix)
//   effective  what the module gets: base, plus modulation offsets (`offset` routes: LFOs, expression),
//              smoothed over ~5 ms so changes don't click
//
// Positions: modulation works along each parameter's own scale, as a position from 0 to 1 (ToPos/FromPos).
// For a Log parameter like a frequency, equal steps of position are equal musical intervals.
//
// Threads: Set/SetPos are for the main loop. Resolve and UpdateAll run at the start of each audio block.
// Values are single floats, which the Cortex-M7 writes in one go, so the audio side never sees half a value.
#pragma once

#include <cstddef>

#include "lib/Module.h"

// The bench tool puts every module there is in one chain (tools/bench/Makefile): it needs far more room than a pedal
#ifndef PEDAL_MAX_MODULES
#define PEDAL_MAX_MODULES 32
#define PEDAL_MAX_PARAMS  224
#endif

class ParamRegistry {
public:
    // The chain's modules plus the global ones (LEDs, its LFOs and envelopes). 16 was too few: a chain of 11
    // modules lost the envelopes.
    static constexpr size_t kMaxModules = PEDAL_MAX_MODULES;
    // A chain of 11 modules already has over 100 with the global ones; 4 envelopes have 20 each
    static constexpr size_t kMaxParams  = PEDAL_MAX_PARAMS;

    // Registers a module and sets its parameters to their defaults. False if the registry is full.
    bool Add(Module &module);

    void InitAll(float sampleRate);  // Calls Init on every module

    size_t Count() const { return count_; }
    int    Find(const char *fullId) const;  // "flinch.duty" -> index, or -1

    // ---- Main loop ----
    // Clamps to the range and rounds Stepped values. Returns the base value stored.
    float Set(int index, float value);
    float SetPos(int index, float pos);  // Same, by position 0..1
    float Get(int index) const { return values_[index]; }       // Base value
    float BasePos(int index) const { return basePos_[index]; }
    float Effective(int index) const { return effective_[index]; }

    // ---- Audio, once per block ----
    // offsets: one position offset per parameter (from the mod matrix), or nullptr.
    // smoothing: one-pole coefficient per block for continuous parameters (1 = no smoothing).
    void Resolve(const float *offsets, float smoothing);
    void UpdateAll(const Context &ctx);  // Hands each module its effective values
    // The same for the first n modules registered only (the chain's: bench fx times them with the chain)
    void UpdateFirst(const Context &ctx, size_t n);

    const ParamDesc &Desc(int index) const { return *entries_[index].desc; }
    const char      *ModuleName(int index) const { return entries_[index].module->Name(); }
    void FullId(int index, char *buf, size_t size) const;  // "module.id"

    // Position 0..1 along a parameter's scale, and back (FromPos rounds Stepped values).
    static float ToPos(const ParamDesc &desc, float value);
    static float FromPos(const ParamDesc &desc, float pos);

private:
    struct Entry {
        Module          *module;
        const ParamDesc *desc;
    };
    struct Slot {
        Module *module;
        size_t  first;    // Index of its first entry
        size_t  nCommon;  // Common parameters, then its own
        size_t  nOwn;
    };

    Entry  entries_[kMaxParams] = {};
    float  values_[kMaxParams] = {};     // Base values
    float  basePos_[kMaxParams] = {};    // Base values as positions
    float  pos_[kMaxParams] = {};        // Smoothed effective positions (audio side)
    float  effective_[kMaxParams] = {};  // What modules get (audio side)
    size_t count_ = 0;
    Slot   slots_[kMaxModules] = {};
    size_t slotCount_ = 0;
    bool primed_ = false;  // Resolve has run once
};
