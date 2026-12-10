// An envelope triggered by the input level: a mod matrix source (`env`) that sweeps parameters when you play.
//
// Level: the RMS of the input over a sliding window (a running sum over the last `window` ms, updated every
// sample), in dBFS. It's taken from an IIR Hilbert pair (two allpass chains 90 degrees apart), so a steady tone
// reads steady even when the window is shorter than its cycle: within +-0.1 dB from 30 Hz to 12 kHz with a 1 ms
// window, where plain x^2 ripples by +-0.85 dB on low E with 5 ms. A full-scale sine reads -3 dB.
//
// It fires when the level rises through `level`, and fires again only after the level has fallen `rearm` dB below
// it. Then, from wherever the output is: rise to `peak` in `attack` ms, move in a straight line to `holdend` over
// `hold` ms (in gate mode it stays at `peak` while the level stays above the re-arm line, then makes that move),
// then fall from `holdend` to 0 in `release` ms. Attack and release each have a curve: linear, fast (quick
// start, slow finish), slow (the opposite), s-curve.
//
// Parameters (env.window, env.level, ...):
//   window  1..50 ms   RMS window: shorter reacts faster
//   level   -80..0 dB  trigger level
//   rearm   1..24 dB   hysteresis
//   mode    shot, gate
//   attack, hold, release (ms); acurve, rcurve; peak, holdend (0..1)
//
// Output 0..1. Route it like an LFO: "route env lpf.freq range 300 3000" (swap the ends to invert it).
// Process() reads the input once per block, after Update(). No hardware access.
#pragma once

#include <cstddef>

#include "lib/Module.h"

class Envelope : public Module {
public:
    static constexpr size_t kMaxWindow = 2400;  // 50 ms at 48 kHz

    using Module::Module;

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

    void Process(const float *in, size_t frames);  // Measures the input, fires, moves the envelope

    float Value() const { return value_; }        // 0..1 at the end of the last block
    float LevelDb() const;                        // RMS now, dBFS (-120 for silence)
    float PeakLevelDb();                          // Highest RMS since the last call: for meters that read slowly
    int   Stage() const { return (int) stage_; }  // 0 idle, 1 attack, 2 hold, 3 release

private:
    enum class StageId { Idle, Attack, Hold, Release };

    // Two allpass chains whose outputs are 90 degrees apart across the guitar's range (an IIR Hilbert pair):
    // i^2 + q^2 is a tone's amplitude^2 at every sample, with none of the ripple x^2 has
    struct Allpass {
        float a2, x1 = 0, x2 = 0, y1 = 0, y2 = 0;
        float Run(float x)
        {
            float y = a2 * (x + y2) - x2;
            x2 = x1; x1 = x; y2 = y1; y1 = y;
            return y;
        }
    };
    float Quadrature(float x);  // i^2 + q^2

    void  Tick(size_t frames);  // Moves the stage clock on (every sample: cheap, no curves)
    float Current() const;      // The output now (once per block, and when it fires)

    float  sampleRate_ = 48000.0f;
    float  squares_[kMaxWindow] = {};
    size_t window_ = 240, at_ = 0;
    double sum_ = 0.0;            // Sum of the last window_ squares
    float  maxPow_ = 0.0f;        // For PeakLevelDb
    Allpass pathI_[4] = {{0.479401f}, {0.876218f}, {0.976597f}, {0.997500f}};
    Allpass pathQ_[4] = {{0.161758f}, {0.733029f}, {0.945350f}, {0.990598f}};
    float   qDelay_ = 0.0f;
    bool    armed_ = true;

    // Settings, as powers and samples
    float levelPow_ = 0.0f, rearmPow_ = 0.0f;
    float attack_ = 0.0f, hold_ = 0.0f, release_ = 0.0f, peak_ = 1.0f, holdEnd_ = 1.0f;
    int   aCurve_ = 0, rCurve_ = 0;
    bool  gate_ = false;

    StageId stage_ = StageId::Idle;
    float   t_ = 0.0f;            // Samples into the stage
    float   from_ = 0.0f;         // Output when the stage began
    float   value_ = 0.0f;
};
