// Every parameter of every module in the chain, with its current value.
//
// At start-up the chain's modules are added; each gets a run of entries: its common parameters (an
// Effect's on/mix) then its own. Values are looked up by full id ("flinch.duty") or index.
//
// Threads: Set() is for the main loop. UpdateAll() runs at the start of each audio block and hands each
// module its values. A value is a single float, which the Cortex-M7 writes in one go, so the audio side
// never sees half a value.
//
// Doesn't: smooth values or apply knob/LFO routing: that's the mod matrix (roadmap step 4).
#pragma once

#include <cstddef>

#include "lib/Module.h"

class ParamRegistry {
public:
    static constexpr size_t kMaxModules = 16;
    static constexpr size_t kMaxParams  = 96;

    // Registers a module and sets its parameters to their defaults. False if the registry is full.
    bool Add(Module &module);

    void InitAll(float sampleRate);         // Calls Init on every module
    void UpdateAll(const Context &ctx);     // Audio side, once per block

    size_t Count() const { return count_; }
    int    Find(const char *fullId) const;  // "flinch.duty" -> index, or -1

    // Clamps to the range and rounds Stepped values. Returns the value stored.
    float Set(int index, float value);
    float Get(int index) const { return values_[index]; }

    const ParamDesc &Desc(int index) const { return *entries_[index].desc; }
    const char      *ModuleName(int index) const { return entries_[index].module->Name(); }

    // Writes "module.id" into buf.
    void FullId(int index, char *buf, size_t size) const;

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
    float  values_[kMaxParams] = {};
    size_t count_ = 0;
    Slot   slots_[kMaxModules] = {};
    size_t slotCount_ = 0;
};
