// Audio file reading (WAV, and MP3/FLAC through miniaudio) and WAV writing for the render tool.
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

// Reads a WAV file with ReadWav, or anything else miniaudio can decode (MP3, FLAC), mixed down to mono
// and converted to 48 kHz like the pedal. MP3/FLAC need software/deps/miniaudio
// (git submodule update --init); without it only WAV is read.
bool ReadAudio(const std::string &path, Audio &audio, std::string &error);

// Writes mono 24-bit PCM, clamping to -1..1 like the pedal's DAC.
bool WriteWav(const std::string &path, const Audio &audio, std::string &error);
