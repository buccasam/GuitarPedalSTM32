#include "lib/dsp/Fft.h"

#include <cmath>

bool Fft::Init(size_t n)
{
    if (n < 16 || n > kMax || (n & (n - 1)) != 0) return false;
    n_ = n;
    for (size_t k = 0; k < n / 2; k++) {
        float a = -2.0f * (float) M_PI * (float) k / (float) n;  // Float: double sin/cos cost ~5 KB of the pedal's flash
        cos_[k] = cosf(a);
        sin_[k] = sinf(a);
    }
    return true;
}

void Fft::Forward(float *re, float *im) const
{
    const size_t n = n_;
    // Bit-reversed order
    for (size_t i = 1, j = 0; i < n; i++) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j |= bit;
        if (i < j) {
            float t = re[i]; re[i] = re[j]; re[j] = t;
            t = im[i]; im[i] = im[j]; im[j] = t;
        }
    }
    // Butterflies
    for (size_t len = 2; len <= n; len <<= 1) {
        size_t half = len >> 1, step = n / len;
        for (size_t i = 0; i < n; i += len) {
            for (size_t k = 0; k < half; k++) {
                float wr = cos_[k * step], wi = sin_[k * step];
                size_t a = i + k, b = a + half;
                float xr = re[b] * wr - im[b] * wi;
                float xi = re[b] * wi + im[b] * wr;
                re[b] = re[a] - xr;
                im[b] = im[a] - xi;
                re[a] += xr;
                im[a] += xi;
            }
        }
    }
}
