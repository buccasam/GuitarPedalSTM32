// An envelope: a mod matrix source (env1..env4) that draws a shape when its trigger fires, to sweep parameters as
// you play. Each envelope has its own trigger.
//
// The trigger is on while its source is above a threshold and off once it falls below the re-arm line under it.
// The envelope fires when it turns on (the rising edge), and can fire again only after it has gone off. Sources:
//   level  the instrument's level: an RMS over this envelope's own window, from the shared Detector. What it
//          looks at (`measure`):
//            level   the level itself: on at `level` dB, off `rearm` dB below it
//            delta   its change over one window: on when it has gone up by `dlevel` dB since a window ago, off
//                    once it has gone down by `drearm` dB (negative) in a window, so a new note fires it even
//                    over one still ringing
//            level-or-delta   on while either is on (OR)
//            level-and-delta  on while both are on (AND): a new note, but only one loud enough
//   exp    the expression pedal: on above `explevel` (0..1 along the pedal, after its heel/toe range), off 0.05
//          below it. The instrument's level isn't read
// The level's window, floor and reset are this envelope's own (they're part of the instrument's calibration):
//   window  1..50 ms     the RMS window (shorter reacts faster)
//   floor   -120..-40 dB samples quieter than this count as silence, so hum and noise don't build the level up
//                        between notes. -120 = off
//   reset   off, on      on: when it fires, the window is emptied: the level drops to 0 and climbs back as it
//                        refills with what came after the trigger, so the pick's attack is forgotten. While it
//                        refills the trigger can't go off (it can't tell), so the note still sounding doesn't
//                        fire it again
//
// Once fired it draws its shape, from wherever the output is: rise to `peak` in `attack` ms, move to `holdend`
// over `hold` ms, then fall from `holdend` to 0 in `release` ms. `holdby` trigger: the hold stays at `peak` while
// the trigger is on, then makes its move. Attack, hold and release each have a curve: linear, fast (quick start,
// slow finish), slow (the opposite), s-curve. The hold has one more, follow-trigger, a plain on/off: up to 1 in
// `attack` ms, 1 for as long as the trigger is on, then the release. `peak`, `hold`, `holdend` and `holdby` don't
// count with it.
//
// Parameters (env1.level, ...):
//   on       off, on    off: no triggers, output 0, so what it's routed to rests at that end
//   source   level, exp (and rise: from before `measure`, the same as level with measure level-and-delta)
//   measure  level, delta, level-or-delta, level-and-delta
//   level    -80..0 dB  trigger level;  rearm 1..10 dB: the re-arm line, under it
//   dlevel   1..80 dB   trigger delta;  drearm -80..-1 dB: the re-arm delta
//   explevel 0..1
//   window, floor, reset: as above
//   holdby   time, trigger
//   retrig   always: a new trigger restarts the envelope from where it is; when-idle: triggers that come before
//            it has finished its release are ignored (and used up: a note still sounding when it ends doesn't fire it)
//   attack, hold, release (ms); acurve, hcurve, rcurve; peak, holdend (0..1)
//
// Output 0..1. Route it like an LFO: "route env1 lpf.freq range 300 3000" (swap the ends to invert it).
// Per sample it slides its window, compares and counts (about 15 cycles); its curve is worked out once per block.
// No hardware access.
#pragma once

#include <cstddef>

#include "lib/Module.h"
#include "lib/mod/Detector.h"

class Envelope : public Module {
public:
    enum class Source { Level, Exp };

    using Module::Module;

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

    // One block, after the detector has measured it. exp: the expression pedal, 0..1.
    void Process(const Detector &detector, float exp, size_t frames);

    float Value() const { return value_; }        // 0..1 at the end of the last block
    bool  Fired() const { return fired_; }        // It triggered during the last block
    int   Stage() const { return (int) stage_; }  // 0 idle, 1 attack, 2 hold, 3 release
    bool  TriggerOn() const { return triggerOn_; }  // Its trigger is on (from turning on until it goes off)
    float LevelDb() const;  // Its level now, dBFS (-120 for silence)
    float TakePeakPow();    // The highest level (mean square) since the last call

private:
    enum class StageId { Idle, Attack, Hold, Release };
    static constexpr size_t kHistory = 64;  // Levels a millisecond apart, for the delta (window <= 50 ms)

    void  Rewindow(const Detector &detector);  // The window's sum again, after its length or floor changed
    float Floored(float sq) const { return sq < floorPow_ ? 0.0f : sq; }
    void  Tick();           // Moves the stage clock on one sample
    // In the hold, kept at the peak by the trigger
    bool  Held() const { return holdByTrigger_ && triggerOn_ && stage_ == StageId::Hold; }
    float Current() const;  // The output now (once per block, and when it fires)

    float sampleRate_ = 48000.0f;
    bool  armed_ = true;
    bool  on_ = true;
    bool  fired_ = false;
    bool  triggerOn_ = false;

    // The trigger's settings, as powers and samples
    Source source_ = Source::Level;
    float  levelPow_ = 0.0f, rearmPow_ = 0.0f;
    bool   useLevel_ = true, useDelta_ = false, both_ = false;  // measure
    bool   levelOn_ = false, deltaOn_ = false;  // Each half of the trigger, with its own re-arm
    float  deltaRatio_ = 10.0f, deltaRearmRatio_ = 0.5f;  // dlevel and drearm as power ratios
    size_t deltaMs_ = 5;  // The window, in ms: the delta is the change over that
    float  expLevel_ = 0.5f;
    size_t window_ = 240;
    float  floorPow_ = 1e-8f;
    bool   reset_ = true;
    bool   rewindow_ = true;

    // Its level
    double sum_ = 0.0;     // Sum of the window's (floored) powers since the last reset
    size_t refill_ = 0;    // Samples until the window holds only what came after the last reset
    size_t since_ = 0;     // Samples since the last reset (up to Detector::kMaxWindow)
    float  peakPow_ = 0.0f;
    float  history_[kHistory] = {};
    size_t historyAt_ = 0, msLeft_ = 0, msLen_ = 48;

    // The shape
    float attack_ = 0.0f, hold_ = 0.0f, release_ = 0.0f, peak_ = 1.0f, holdEnd_ = 1.0f;
    int   aCurve_ = 0, hCurve_ = 0, rCurve_ = 0;
    bool  holdByTrigger_ = false;
    bool  whenIdle_ = false;  // retrig = when-idle

    StageId stage_ = StageId::Idle;
    float   t_ = 0.0f;     // Samples into the stage
    float   from_ = 0.0f;  // Output when the stage began
    float   value_ = 0.0f;
};
