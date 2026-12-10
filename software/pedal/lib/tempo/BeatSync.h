// BeatSync: locks a cycle to the tap tempo, one cycle per note length ("1/8", "4/1" ...).
//
// For anything with a `sync` parameter beside its `rate` (the LFOs, Tremolo, Chorus, Flanger). Give the parameter
// kSyncLabels (0 = off, then 4/1 .. 1/16); kSyncBeats turns its value into beats per cycle.
//
//   sync_.Advance(ctx);                                  // Every block, synced or not: counts the beats
//   float beats = BeatSync::Beats(p[kSync]);             // 0 when off
//   if (beats > 0) phase = sync_.Phase(ctx, beats);      // 0..1, locked to the beat
//
// Phase() is where the cycle is at the end of the block (the tempo clock has already moved on when modules
// update): right for a value held for the whole block (the LFOs). Effects that run their own phase sample by
// sample start each block from StartPhase(), where the cycle is at the block's first sample.
//
// Synced cycles are locked to the beat, so tapping the tempo realigns them. Cycles longer than one beat
// (2/1 is two bars) count whole beats to stay in step.
#pragma once

#include <cmath>

#include "lib/Module.h"

class BeatSync {
public:
    static const char *const kSyncLabels[];  // off, 4/1, 2/1, 1/1, 1/2, 1/4, 1/4T, 1/8, 1/8T, 1/16
    static constexpr float kSyncMax = 9.0f;  // The sync parameter's max (its min is 0, off)

    // Beats (quarter notes) per cycle for a sync parameter's value; 0 = off
    static float Beats(float sync);

    void Reset() { beats_ = lastBeatPhase_ = 0.0f; }

    // Once per block, before Phase()
    void Advance(const Context &ctx)
    {
        if (ctx.beatPhase < lastBeatPhase_) beats_ += 1.0f;
        lastBeatPhase_ = ctx.beatPhase;
    }

    // Where in a cycle of beatsPerCycle beats the block ends: 0..1
    float Phase(const Context &ctx, float beatsPerCycle)
    {
        // 48 beats is a whole number of cycles of every length (16 beats down to 1/3), so wrapping the
        // count there keeps the phase continuous and the float precise
        if (beats_ >= 48.0f) beats_ -= 48.0f;
        return fmodf((beats_ + ctx.beatPhase) / beatsPerCycle, 1.0f);
    }

    // Where it is at the block's first sample: 0..1
    float StartPhase(const Context &ctx, float beatsPerCycle)
    {
        if (beats_ >= 48.0f) beats_ -= 48.0f;
        float beats = beats_ + ctx.beatPhase - (float) ctx.frames * ctx.bpm / (60.0f * ctx.sampleRate);
        if (beats < 0.0f) beats += 48.0f;
        return fmodf(beats / beatsPerCycle, 1.0f);
    }

private:
    float beats_ = 0.0f;  // Whole beats counted since start
    float lastBeatPhase_ = 0.0f;
};
