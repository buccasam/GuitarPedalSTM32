// The mod matrix: which control drives which parameter.
//
// A route connects a source (knob, expression, footswitch, toggle, LFO) to a destination parameter:
//
//   abs      The source sets the parameter's base value across its range, or between lo and hi when
//            they're given (a knob at 0 gives lo, at 1 hi). amount scales the range used; a negative amount
//            turns it around. Knob routes use soft takeover: after a preset load or a `set`, a knob only
//            takes over once it passes through the current value, so nothing jumps.
//   offset   Added to the base value, as a fraction of the range (amount 0.5 = up to half the range).
//            For LFOs and expression sweeps. Applied on the audio side and smoothed.
//   trigger  Fires on each press (rising edge). On tempo.tap it taps the tempo; on a parameter it flips
//            it between lo and hi (by default its minimum and maximum, e.g. an effect's `on`).
//   long     Footswitches: flips like trigger, but only once the switch has been held for the long-press
//            time (1.5 s by default: SetPressTimes), while it's still down.
//   double   Footswitches: flips like trigger on a double tap: a second press within the double-tap time
//            (0.4 s) of the first. A third press starts a new pair.
//
// For a footswitch on a parameter: trigger = "flips on each press", abs = "while held" (lo released, hi
// down), long = "long press", double = "double tap". Each route on a switch chooses its own, so one switch
// can flip one thing on a press and another on a long press (the press flips the first either way).
//   range    The source sweeps the parameter between two values, lo and hi: an LFO's -1 and +1 (or a
//            knob's 0 and 1) land exactly on them. Like offset it's applied on the audio side and smoothed,
//            and while it's routed it replaces the parameter's own value.
//
// A range's two ends can be driven too, by any source: a knob that moves where an envelope's sweep starts, an LFO that
// slowly shifts all of it. Such a route goes to a part of the sweep on a parameter (RoutePart), and is itself a range:
//   lo, hi          the sweep's ends
//   centre, width   the same two ends as a middle, and how far apart they are (0..1 of the parameter's travel, half of
//                   it either side; which end is the higher one stays as it is)
// What isn't driven stays as the range has it. A route to a part does nothing while the parameter has no range.
//
// One knob on several parameters (abs) moves them together: once it has taken over one of them, turning it on takes
// over the others, each between its own ends (so one can go up as the other goes down).
//
// Source values are 0..1 (toggles: 0 left, 0.5 middle, 1 right), LFOs -1..1. Footswitches are 1 while held
// (SetLatch makes one latch instead, flipping 0 <-> 1 on each press: older presets' `mode fs1 latch`; the
// routes' own modes are the way now). Expression is mapped through its heel/toe range.
//
// Threads: everything is main loop except ComputeOffsets, which the audio interrupt calls once per block.
// Route edits go to a second copy of the table, which then replaces the live one with a single write, so
// the audio side never reads a half-edited route. (One core: the interrupt always runs to completion, so
// it can't be in the middle of reading a table when the main loop swaps them.)
//
// No hardware access: the app feeds in the control readings.
#pragma once

#include <cstddef>
#include <cstdint>

#include "lib/params/ParamRegistry.h"

enum class ModSource : uint8_t {
    Knob1, Knob2, Knob3, Knob4, Knob5, Knob6,
    Exp,
    Fs1, Fs2,
    Tog1, Tog2,
    LfoA, LfoB, LfoC, LfoD, LfoE, LfoF, LfoG, LfoH,  // Set by the engine's Lfo modules
    Env1, Env2, Env3, Env4,                          // Set by the engine's input envelopes, 0..1
    Beat,     // 1 at the start of each beat, for a moment: a tempo LED
    Engaged,  // 1 while the chain's effects are on (chain.on)
    Count
};

// The most LFOs and input envelopes a chain can have; each chain says how many it uses (app/Chain.h)
constexpr int kMaxLfos = 8;
constexpr int kMaxEnvelopes = 4;

enum class RouteMode : uint8_t { Abs, Offset, Trigger, Range, Long, Double };

constexpr int kDestTempoTap = -2;  // Destination "tempo.tap"

// What of the destination a route drives: the parameter itself, or a part of the range that sweeps it
enum class RoutePart : uint8_t { Value, Lo, Hi, Centre, Width };

struct Route {
    ModSource    src;
    int16_t   dest;    // Parameter index, or kDestTempoTap
    float     amount;
    RouteMode mode;
    float     lo, hi;  // The positions (0..1 along the parameter's curve) range, abs and trigger routes span
    // Main loop state for abs routes
    bool  picked;      // Soft takeover done: the source now controls the parameter
    float lastPos;     // Position last applied (or seen, before takeover); -1 = none yet
    RoutePart part;
};

class ModMatrix {
public:
    static constexpr size_t kMaxRoutes = 32;

    void Init(ParamRegistry *registry);

    // ---- Sources (main loop) ----
    void  SetSource(ModSource s, float value);  // Raw reading; footswitches 0/1
    // A control turned from somewhere else (the web page's picture of the pedal). A knob or the expression pedal stays
    // there until the real one is moved
    void  TurnSource(ModSource s, float value);
    float SourceValue(ModSource s) const { return out_[(int) s]; }
    const volatile float *Sources() const { return out_; }  // Every source's value, by ModSource
    void  SetLatch(ModSource fs, bool latch);   // Footswitch momentary (false) or latching (true)
    bool  Latch(ModSource fs) const { return latch_[(int) fs]; }
    void  SetExpRange(float heel, float toe);
    void  SetPressTimes(uint32_t longMs, uint32_t doubleMs) { longMs_ = longMs; doubleMs_ = doubleMs; }
    void  PressTimes(uint32_t *longMs, uint32_t *doubleMs) const { *longMs = longMs_; *doubleMs = doubleMs_; }
    void  SetLfo(int index, float value) { out_[(int) ModSource::LfoA + index] = value; }  // Audio side, -1..1
    void  SetEnv(int index, float value) { out_[(int) ModSource::Env1 + index] = value; }   // Audio side, 0..1
    void  SetLevel(ModSource s, float value) { out_[(int) s] = value; }  // Audio side, 0..1: Beat, Engaged
    void  ExpRange(float *heel, float *toe) const { *heel = expHeel_; *toe = expToe_; }

    // ---- Routes (main loop) ----
    // Index; -1 if the table is full; -2 if mode is offset or range and dest already has such a route (one
    // sweep per parameter: two would add up to nonsense), the same for a part. lo and hi are positions (a width:
    // 0..1); offset routes ignore them. A part other than Value needs mode range.
    int          AddRoute(ModSource src, int dest, float amount, RouteMode mode, float lo = 0.0f, float hi = 1.0f,
                          RoutePart part = RoutePart::Value);
    int          SweepOf(int dest, RoutePart part = RoutePart::Value) const;  // Index of the offset/range route on it, or -1
    bool         SetRange(size_t index, float lo, float hi);  // A range, abs or trigger route's ends, as positions
    bool         RemoveRoute(size_t index);
    void         ClearRoutes();
    size_t       RouteCount() const { return counts_[active_]; }
    const Route &GetRoute(size_t index) const { return tables_[active_][index]; }

    // Every route takes effect now (power-up: the knobs and switches are the truth). Until then, a knob
    // route waits for soft takeover and a switch route for the switch to move.
    void PickAll();
    void PickSource(ModSource s);    // Routes from s take effect now
    void OnParamSet(int dest);    // dest was set directly: its knob routes wait for soft takeover

    // Applies abs routes and fires triggers, long presses and double taps. Call often from the main loop
    // (the pedal: every ms). nowMs: a millisecond clock, for the press times.
    using TriggerHandler = void (*)(ModSource src, int dest);
    void ControlUpdate(uint32_t nowMs, TriggerHandler onTapTempo);

    // ---- Audio, once per block ----
    // Adds every offset route's contribution, as positions, into offsets[] (one per parameter, zeroed here).
    void ComputeOffsets(float *offsets, size_t count);

    // ---- Names ----
    static const char *SourceName(ModSource s);
    static bool        ParseSource(const char *name, ModSource *s);
    static const char *ModeName(RouteMode m);
    static bool        ParseMode(const char *name, RouteMode *m);
    static const char *PartName(RoutePart p);  // "lo"; "" for Value
    static bool        ParsePart(const char *name, RoutePart *p);

private:
    static bool IsContinuous(ModSource s) { return s <= ModSource::Exp || s >= ModSource::LfoA; }

    // Where an abs route puts its parameter, as a position between lo and hi: amount scales the range,
    // negative turns it around
    float AbsPos(const Route &r) const
    {
        float v = out_[(int) r.src];
        float u = r.amount >= 0.0f ? r.amount * v : 1.0f + r.amount * v;
        return r.lo + (r.hi - r.lo) * u;
    }
    // A source as 0..1: LFOs swing -1..1, the others already are
    float Unit(ModSource s) const
    {
        float v = out_[(int) s];
        return s >= ModSource::LfoA && s <= ModSource::LfoH ? 0.5f * (v + 1.0f) : v;
    }
    void DriveEnds(const Route *const *parts, size_t n, int dest, float *lo, float *hi) const;
    bool SourcePicked(ModSource s) const;  // An abs route from s has taken over
    void Pick(Route &r);
    void Flip(const Route &r);  // A trigger, long or double route fired

    Route *BeginEdit();  // Copy of the live table to change
    void   EndEdit();    // Makes the copy live

    ParamRegistry *registry_ = nullptr;

    Route            tables_[2][kMaxRoutes] = {};
    size_t           counts_[2] = {};
    volatile uint8_t active_ = 0;  // The live table

    static constexpr int kSources = (int) ModSource::Count;
    float         raw_[kSources] = {};
    volatile float out_[kSources] = {};
    float         real_[kSources] = {};    // Knobs and expression: the real one's last reading
    bool          turned_[kSources] = {};  // Turned from elsewhere since the real one last moved
    float         heldAt_[kSources] = {};  // Knobs: where it was when a value it drives was last set some other way
    bool          latch_[kSources] = {};
    bool          rising_[kSources] = {};  // Press not yet handled by ControlUpdate
    // Footswitch press timing, in ControlUpdate's clock
    uint32_t      longMs_ = 1500, doubleMs_ = 400;
    uint32_t      downAt_[kSources] = {};   // When the current press started
    bool          longDone_[kSources] = {}; // This press already fired its long press
    uint32_t      tapAt_[kSources] = {};    // When the first press of a possible double tap was
    bool          tapArmed_[kSources] = {}; // A first press is waiting for its second
    float         expHeel_ = 0.0f, expToe_ = 1.0f;
};
