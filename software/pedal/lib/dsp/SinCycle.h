// SinCycle: a cheap sine for LFOs and fades, where sinf's precision isn't needed.
#pragma once

#include <cstdint>

// sin(2 pi phase) for any phase, within 0.001: a parabola, refined. A fraction of sinf's cost
inline float SinCycle(float phase)
{
    float t = phase - (float) (int32_t) phase;  // 0..1 (or -1..0 for negative phases)
    if (t < 0.0f) t += 1.0f;
    float x = 1.0f - 2.0f * t;                   // sin(2 pi t) = sin(pi x), x in -1..1
    float y = 4.0f * x * (1.0f - (x < 0.0f ? -x : x));
    return 0.225f * (y * (y < 0.0f ? -y : y) - y) + y;
}
