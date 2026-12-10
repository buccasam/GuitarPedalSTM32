// The input level, for the envelopes (lib/mod/Envelope): one detector feeds both, so the expensive part runs once.
//
// Level: the RMS of the input over a sliding window (a running sum over the last `window` ms, updated every
// sample), in dBFS. It's taken from an IIR Hilbert pair (two allpass chains 90 degrees apart), so a steady tone
// reads steady even when the window is shorter than its cycle: within +-0.1 dB from 30 Hz to 12 kHz with a 1 ms
// window, where plain x^2 ripples by +-0.85 dB on low E with 5 ms. A full-scale sine reads -3 dB.
//
// Parameter: detect.window, 1..50 ms (shorter reacts faster). About 70 cycles a sample on the M7.
// No hardware access.
#pragma once

#include <cstddef>

#include "lib/Module.h"

class Detector : public Module {
public:
    static constexpr size_t kMaxWindow = 2400;  // 50 ms at 48 kHz

    using Module::Module;

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

    // Measures one block of input. Power() then holds the level of each of its samples (mean square, linear).
    void Process(const float *in, size_t frames);
    const float *Power() const { return power_; }

    float LevelDb() const;  // RMS now, dBFS (-120 for silence)
    float PeakLevelDb();    // Highest RMS since the last call: for meters that read slowly

private:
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

    float   sampleRate_ = 48000.0f;
    float   squares_[kMaxWindow] = {};
    size_t  window_ = 240, at_ = 0;
    double  sum_ = 0.0;      // Sum of the last window_ squares
    float   maxPow_ = 0.0f;  // For PeakLevelDb
    float   power_[kMaxBlockFrames] = {};
    Allpass pathI_[4] = {{0.479401f}, {0.876218f}, {0.976597f}, {0.997500f}};
    Allpass pathQ_[4] = {{0.161758f}, {0.733029f}, {0.945350f}, {0.990598f}};
    float   qDelay_ = 0.0f;
};
