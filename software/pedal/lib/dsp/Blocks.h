// Signal operations with no parameters, for wiring a chain together (see app/chains/).
// Each works on a block of samples. To sum with gains, use Mixer (lib/dsp/Mixer.h).
#pragma once

#include <cstddef>

// Copies one signal into two buffers. outA or outB may be in itself.
inline void Split(const float *in, float *outA, float *outB, size_t frames)
{
    for (size_t i = 0; i < frames; i++) {
        float s = in[i];
        outA[i] = s;
        outB[i] = s;
    }
}

// out = a * b, sample by sample: ring modulation when b is an audio-rate oscillator, amplitude modulation
// when b is a slow 0..1 signal. out may be a or b.
inline void Multiply(const float *a, const float *b, float *out, size_t frames)
{
    for (size_t i = 0; i < frames; i++) {
        out[i] = a[i] * b[i];
    }
}
