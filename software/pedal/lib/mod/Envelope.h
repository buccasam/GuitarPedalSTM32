// An envelope triggered by the input level: a mod matrix source (`env`) that sweeps parameters when you play.
//
// Level: the RMS of the input over a sliding window (exact: a running sum of squares over the last `window`
// ms, updated every sample), in dBFS. A full-scale sine reads -3 dB.
//
// Up to three trigger layers, each with its own level and envelope. A layer fires when the RMS rises through its
// level, and fires again only after the RMS has fallen `rearm` dB below it. A higher layer overrides a lower
// one (a hard pick first passes the lower levels, a few ms earlier, so a loud note starts on the lower layer and
// is taken over by the higher one); a lower layer can't interrupt a higher one until it reaches its release.
//
// Each layer's envelope: from wherever the output is, rise to `peak` in `attack` ms, stay for `hold` ms (in gate
// mode: for as long as the RMS stays above the layer's level, then `hold`), then fall to 0 in `release` ms.
// Attack and release each have a curve: linear, fast (quick start, slow finish), slow (the opposite), s-curve.
//
// Parameters (env.window, env.layers, env.level1, env.attack1, ...):
//   window 1..50 ms     RMS window: shorter reacts faster, longer reads steadier
//   layers 1..3         how many layers are in use
//   mode   shot, gate
//   rearm  1..24 dB     hysteresis
//   per layer n = 1..3: level<n> (dBFS), attack<n>, hold<n>, release<n> (ms), acurve<n>, rcurve<n>, peak<n> (0..1)
//
// Output 0..1. Route it like an LFO: "route env lpf.freq range 300 3000" (swap the ends to invert it).
// Process() reads the input once per block, after Update(). No hardware access.
#pragma once

#include <cstddef>

#include "lib/Module.h"

class Envelope : public Module {
public:
    static constexpr int    kLayers = 3;
    static constexpr size_t kMaxWindow = 2400;  // 50 ms at 48 kHz

    using Module::Module;

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

    void Process(const float *in, size_t frames);  // Measures the input, fires layers, moves the envelope

    float Value() const { return value_; }        // 0..1 at the end of the last block
    float LevelDb() const;                        // RMS now, dBFS (-120 for silence)
    float PeakLevelDb();                          // Highest RMS since the last call: for meters that read slowly
    int   Layer() const { return layer_; }        // Layer running (1..3), 0 when idle
    int   Stage() const { return (int) stage_; }  // 0 idle, 1 attack, 2 hold, 3 release

private:
    enum class StageId { Idle, Attack, Hold, Release };
    struct LayerSettings { float levelPow, rearmPow, attack, hold, release, peak; int aCurve, rCurve; };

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

    void  Fire(int layer);
    float Advance(size_t frames);  // Moves the stage clock on, returns the output

    float  sampleRate_ = 48000.0f;
    float  squares_[kMaxWindow] = {};
    size_t window_ = 240, at_ = 0;
    double sum_ = 0.0;            // Sum of squares_[0..window_)
    float  maxPow_ = 0.0f;        // For PeakLevelDb
    Allpass pathI_[4] = {{0.479401f}, {0.876218f}, {0.976597f}, {0.997500f}};
    Allpass pathQ_[4] = {{0.161758f}, {0.733029f}, {0.945350f}, {0.990598f}};
    float   qDelay_ = 0.0f;
    bool   armed_[kLayers] = {true, true, true};

    LayerSettings set_[kLayers] = {};
    int     layers_ = 1;
    bool    gate_ = false;

    StageId stage_ = StageId::Idle;
    int     layer_ = 0;           // 1-based, 0 = idle
    float   t_ = 0.0f;            // Samples into the stage
    float   from_ = 0.0f;         // Output when the stage began
    float   value_ = 0.0f;
};
