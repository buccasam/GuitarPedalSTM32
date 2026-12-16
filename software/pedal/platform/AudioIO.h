// Audio in and out through the CS4270 codec (SAI1 + DMA).
//
// Each time DMA finishes half of its buffer, the samples are converted to floats in -1..1 and the app's
// callback runs, from the SAI DMA interrupt. The pedal is mono: the guitar is the codec's left channel,
// and the right output is always silent. Output is clamped to -1..1, and goes out one block (0.25 ms) later, so the
// callback has a whole block's time.
//
// Doesn't: process audio, read controls, or switch the relay.
#pragma once

#include <cstddef>

constexpr float  kSampleRate  = 48000.0f;
constexpr size_t kBlockFrames = 12;  // Frames per callback: 250 us at 48 kHz

// Runs in the audio interrupt: must not block, print or allocate.
using AudioCallback = void (*)(const float *in, float *out, size_t frames);

// Starts the SAI clocks, sets up the codec over I2C and starts audio DMA.
// The callback runs for every block from then on. Returns false if the codec didn't respond.
bool AudioIO_Start(AudioCallback callback);

// Keeps the audio callback from running while the main loop reads values it writes. Turns all
// interrupts off, so keep the section to a few lines.
void AudioIO_Lock();
void AudioIO_Unlock();
