// The virtual pedal's audio: a sound card in place of the pedal's codec.
//
// The pedal's App calls AudioIO_Start (platform/AudioIO.h) with its callback; main() then opens a device with
// Audio_Open. Whatever the device's buffer size, the callback runs on 12-frame blocks at 48 kHz, as on the
// board. Two backends: AudioMiniaudio.cpp (WASAPI on Windows, PulseAudio/ALSA on Linux, Core Audio on macOS;
// needs software/deps/miniaudio) and AudioNone.cpp (no sound card: silence in, nothing out, in real time).
#pragma once

#include <cstddef>

struct AudioOptions {
    int  input = -1;       // Capture device index from Audio_ListDevices; -1 = the system default
    int  output = -1;      // Playback device index; -1 = the system default
    int  channel = 0;      // Input channel the guitar is on, from 0
    int  period = 64;      // Frames per device buffer asked for (the backend may pick another)
    bool shared = false;     // WASAPI shared mode (Windows) instead of exclusive: other programs can play too,
                             // but the latency is much higher (~60 ms instead of ~8 ms on a Focusrite)
};

// Prints "in <index> <name>" and "out <index> <name>" lines, a "*" after the index marking the default
bool Audio_ListDevices();
bool Audio_Open(const AudioOptions &options);  // Opens and starts; prints "audio ..." with what it got
void Audio_Close();

// For the backends: runs the pedal on one device buffer. in has inChannels interleaved channels (the guitar
// on channel), out gets the pedal's mono output on every one of its outChannels.
void Audio_Run(const float *in, int inChannels, int channel, float *out, int outChannels, size_t frames);
