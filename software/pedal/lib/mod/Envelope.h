// An envelope triggered by the input level: a mod matrix source (env1, env2) that sweeps parameters when you play.
// The level comes from the shared Detector (lib/mod/Detector).
//
// It fires when the level rises through `level`, and fires again only after the level has fallen `rearm` dB below
// it. Then, from wherever the output is: rise to `peak` in `attack` ms, move to `holdend` over `hold` ms (in gate
// mode it stays at `peak` while the level stays above the re-arm line, then makes that move), then fall from
// `holdend` to 0 in `release` ms. Attack, hold and release each have a curve: linear, fast (quick start, slow
// finish), slow (the opposite), s-curve.
//
// Parameters (env1.level, ...):
//   on      off, on    off: ignores the input and outputs 0, so what it's routed to rests at that end
//   level   -80..0 dB  trigger level
//   rearm   1..24 dB   hysteresis
//   mode    shot, gate
//   retrig  always: a new trigger restarts the envelope from where it is; when-idle: triggers that come before
//           it has finished its release are ignored (and used up: a note still sounding when it ends doesn't fire it)
//   attack, hold, release (ms); acurve, hcurve, rcurve (hcurve linear: the hold moves in a straight line);
//   peak, holdend (0..1)
//
// Output 0..1. Route it like an LFO: "route env1 lpf.freq range 300 3000" (swap the ends to invert it).
// Per sample it only compares and counts (about 10 cycles); its curve is worked out once per block.
// No hardware access.
#pragma once

#include <cstddef>

#include "lib/Module.h"

class Envelope : public Module {
public:
    using Module::Module;

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

    // One block: power is the Detector's level for each sample (mean square, linear); settled is false where
    // the detector is refilling after a reset (no re-arming there)
    void Process(const float *power, const bool *settled, size_t frames);

    float Value() const { return value_; }        // 0..1 at the end of the last block
    bool  Fired() const { return fired_; }        // It triggered during the last block
    int   Stage() const { return (int) stage_; }  // 0 idle, 1 attack, 2 hold, 3 release

private:
    enum class StageId { Idle, Attack, Hold, Release };

    void  Tick();             // Moves the stage clock on one sample
    float Current() const;    // The output now (once per block, and when it fires)

    float sampleRate_ = 48000.0f;
    bool  armed_ = true;
    bool  on_ = true;
    bool  fired_ = false;

    // Settings, as powers and samples
    float levelPow_ = 0.0f, rearmPow_ = 0.0f;
    float attack_ = 0.0f, hold_ = 0.0f, release_ = 0.0f, peak_ = 1.0f, holdEnd_ = 1.0f;
    int   aCurve_ = 0, hCurve_ = 0, rCurve_ = 0;
    bool  gate_ = false;
    bool  whenIdle_ = false;  // retrig = when-idle

    StageId stage_ = StageId::Idle;
    float   t_ = 0.0f;     // Samples into the stage
    float   from_ = 0.0f;  // Output when the stage began
    float   value_ = 0.0f;
};
