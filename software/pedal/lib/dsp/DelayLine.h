// DelayLine: the last N samples of a signal, read back at any delay, fractions of a sample included.
//
// For effects built on a moving delay (chorus, flanger, detune). Read before Write in each sample:
//
//   float wet = line.Read(delay);  // delay in samples, >= 2 (sample n - delay)
//   line.Write(in);                // sample n
//
// Reads interpolate with a 4-point cubic (Hermite), which keeps the top end when the delay sweeps: linear
// interpolation dulls it and adds a faint "zipper" as the fraction moves. N is a power of two (it wraps
// with a mask); delays are clamped to 2 .. N - 2.
//
// SinCycle (lib/dsp/SinCycle.h, included here) is the cheap sine these effects sway with.
#pragma once

#include <cstddef>
#include <cstdint>

#include "lib/dsp/SinCycle.h"

template <size_t N>
class DelayLine {
    static_assert(N >= 8 && (N & (N - 1)) == 0, "N must be a power of two");

public:
    static constexpr float kMaxDelay = (float) (N - 2);

    void Clear()
    {
        for (size_t i = 0; i < N; i++) buf_[i] = 0.0f;
        pos_ = 0;
    }

    void Write(float x)
    {
        buf_[pos_] = x;
        pos_ = (pos_ + 1) & kMask;
    }

    // The sample `delay` samples before the one about to be written
    float Read(float delay) const
    {
        if (delay < 2.0f) delay = 2.0f;
        if (delay > kMaxDelay) delay = kMaxDelay;
        size_t i = (size_t) delay;
        float f = delay - (float) i;
        size_t at = pos_ - i;  // Wraps through the mask, like everything here
        float xm1 = buf_[(at + 1) & kMask];  // One sample newer
        float x0  = buf_[at & kMask];
        float x1  = buf_[(at - 1) & kMask];  // One sample older
        float x2  = buf_[(at - 2) & kMask];
        float c1 = 0.5f * (x1 - xm1);
        float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
        float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
        return ((c3 * f + c2) * f + c1) * f + x0;
    }

private:
    static constexpr size_t kMask = N - 1;
    float  buf_[N] = {};
    size_t pos_ = 0;
};
