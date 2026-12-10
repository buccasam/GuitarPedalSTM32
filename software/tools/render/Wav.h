// Minimal WAV file reading and writing for the render tool.
#pragma once

#include <string>
#include <vector>

struct Audio {
    float              sampleRate = 48000.0f;
    std::vector<float> samples;  // Mono, -1..1
};

// Reads 16/24/32-bit PCM or 32-bit float WAV. Multi-channel files use the first (left) channel,
// as the pedal does. Returns false and fills error on failure.
bool ReadWav(const std::string &path, Audio &audio, std::string &error);

// Writes mono 24-bit PCM, clamping to -1..1 like the pedal's DAC.
bool WriteWav(const std::string &path, const Audio &audio, std::string &error);
