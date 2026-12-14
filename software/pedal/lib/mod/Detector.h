// The input's power, sample by sample, for the envelopes' triggers (lib/mod/Envelope): the expensive part, run
// once for all of them. Each envelope then keeps its own RMS window over it, with its own length, floor and reset,
// which costs it a few cycles a sample.
//
// The power comes from an IIR Hilbert pair (two allpass chains 90 degrees apart): i^2 + q^2 is a tone's
// amplitude^2 at every sample, so a steady tone reads steady even when an RMS window is shorter than its cycle:
// within +-0.1 dB from 30 Hz to 12 kHz with a 1 ms window, where plain x^2 ripples by +-0.85 dB on low E with
// 5 ms. It's halved, so a sine's RMS reads as usual: a full-scale sine is -3 dB.
//
// The last 50 ms are kept (and the block being processed), so a window up to 50 ms can slide over them.
// About 60 cycles a sample on the M7. Not a module: it has no settings.
// No hardware access.
#pragma once

#include <cstddef>

#include "lib/Module.h"

class Detector {
public:
    static constexpr size_t kMaxWindow = 2400;  // 50 ms at 48 kHz
    static constexpr size_t kRing = kMaxWindow + kMaxBlockFrames;

    void Init();

    // Measures one block of input. Then, while the envelopes run over the same block:
    void Process(const float *in, size_t frames);
    // The power `back` samples before this block's sample i (back 0: sample i itself). back + frames <= kRing.
    float Back(size_t i, size_t back) const { return ring_[(start_ + i + kRing - back) % kRing]; }

private:
    // Two allpass chains whose outputs are 90 degrees apart across the guitar's range
    struct Allpass {
        float a2, x1 = 0, x2 = 0, y1 = 0, y2 = 0;
        float Run(float x)
        {
            float y = a2 * (x + y2) - x2;
            x2 = x1; x1 = x; y2 = y1; y1 = y;
            return y;
        }
    };

    float   ring_[kRing] = {};
    size_t  start_ = 0;  // Where this block's first sample is
    size_t  at_ = 0;     // Where the next sample goes
    Allpass pathI_[4] = {{0.479401f}, {0.876218f}, {0.976597f}, {0.997500f}};
    Allpass pathQ_[4] = {{0.161758f}, {0.733029f}, {0.945350f}, {0.990598f}};
    float   qDelay_ = 0.0f;
};
