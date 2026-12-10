// The virtual pedal's audio: a sound card in place of the pedal's codec.
//
// The pedal's App calls AudioIO_Start (platform/AudioIO.h) with its callback; main() then opens a device with
// Audio_Open. Whatever the device's buffer size, the callback runs on 12-frame blocks at 48 kHz, as on the
// board. Two backends: AudioMiniaudio.cpp (WASAPI on Windows, PulseAudio/ALSA on Linux, Core Audio on macOS;
// needs software/deps/miniaudio) and AudioNone.cpp (no sound card: silence in, nothing out, in real time).
#pragma once

#include <cstddef>
#include <cstdint>

struct AudioOptions {
    int  asio = -1;        // Windows: an ASIO driver index from Audio_ListDevices, for input and output both
    int  input = -1;       // Capture device index from Audio_ListDevices; -1 = the system default
    int  output = -1;      // Playback device index; -1 = the system default
    int  channel = 0;      // Input channel the guitar is on, from 0
    int  period = 64;      // Frames per device buffer asked for (the backend may pick another)
    bool measure = false;    // --measure-latency: clicks out, timed back in (needs a cable from an output to the input)
    bool shared = false;     // WASAPI shared mode (Windows) instead of exclusive: other programs can play too,
                             // but the latency is much higher (~50 ms instead of ~7-9 ms on a Focusrite)
};

// Prints "in <index> <name>" and "out <index> <name>" lines, a "*" after the index marking the default
bool Audio_ListDevices();
bool Audio_Open(const AudioOptions &options);  // Opens and starts; prints "audio ..." with what it got
void Audio_Close();

struct AudioStats {
    float    latencyMs;  // Input to output through the PC, not counting the drivers' own
    float    ringMs;     // Of that, the time waiting between the input and output streams
    uint32_t underruns;  // The output ran out of input: a short silence
    uint32_t drops;      // Input skipped to keep the latency down
    uint32_t overflows;  // Input lost because the output side stalled
    float    loadPeak;   // Longest output callback since the last call, % of its period
    bool     exclusive;
    bool     asio = false;
};
bool Audio_Stats(AudioStats *stats);  // False when there's no sound card
// --measure-latency: the last click's time from leaving the PC to coming back in, how many came back, how many
// didn't. False when not measuring.
bool Audio_Measured(float *ms, uint32_t *count, uint32_t *missed);

// For the backends: runs the pedal on one device buffer. in has inChannels interleaved channels (the guitar
// on channel, input gain already applied), out gets the pedal's mono output on every one of its outChannels.
void Audio_Run(const float *in, int inChannels, int channel, float *out, int outChannels, size_t frames);
