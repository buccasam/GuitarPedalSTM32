// FastDb: levels to dB and back, quick enough for every sample (a compressor's gain). Within 0.01 dB; DbGain
// (lib/dsp/DbGain.h) is the exact one, for parameters.
#pragma once

#include <cstdint>
#include <cstring>

// 20 log10(x), for x > 0
inline float FastToDb(float x)
{
    uint32_t bits;
    memcpy(&bits, &x, 4);
    const float exponent = (float) ((int32_t) (bits >> 23) - 127);
    bits = (bits & 0x7FFFFFu) | 0x3F800000u;
    float m;  // 1..2
    memcpy(&m, &bits, 4);
    const float log2 = exponent + ((0.15824871f * m - 1.05187502f) * m + 3.04788415f) * m - 2.15310000f;
    return 6.0205999f * log2;
}

// 10^(db / 20), for -700..700 dB
inline float FastFromDb(float db)
{
    const float x = db * 0.16609640f;
    int32_t whole = (int32_t) x;
    if (x < (float) whole) whole--;
    const float f = x - (float) whole;
    const uint32_t bits = (uint32_t) (whole + 127) << 23;
    float scale;
    memcpy(&scale, &bits, 4);
    return scale * (1.0f + f * (0.69583354f + f * (0.22606716f + f * 0.07809930f)));
}
