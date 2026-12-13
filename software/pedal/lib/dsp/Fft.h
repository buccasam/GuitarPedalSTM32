// Fft: in-place radix-2 complex FFT, sizes 16..kMax (powers of two), with its tables built once by Init.
//
// Plain C++ so it runs on the PC tools as on the pedal; on the pedal CMSIS-DSP's arm_rfft_fast_f32 would be
// faster, behind the same interface.
#pragma once

#include <cstddef>

class Fft {
public:
    static constexpr size_t kMax = 8192;

    // n: a power of two, 16..kMax. Returns false (and does nothing) for any other size.
    bool Init(size_t n);
    size_t Size() const { return n_; }

    // Forward transform of re[0..n) + i im[0..n), in place
    void Forward(float *re, float *im) const;

private:
    size_t n_ = 0;
    float  cos_[kMax / 2] = {};
    float  sin_[kMax / 2] = {};
};
