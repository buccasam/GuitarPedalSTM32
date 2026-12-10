// The pedal's one tempo: the BPM, and a running beat phase that anything tempo-synced reads
// (effects, LFOs, a tempo LED).
//
// The main loop sets the tempo (SetBpm) and realigns the beat (ResetPhase, e.g. on each tap).
// The audio callback calls Advance once per block, which moves the phase on. The two sides never write
// the same variable: a phase reset is passed to the audio side as a flag.
//
// Doesn't: measure taps (TapTempo does), or know about note divisions: callers multiply SamplesPerBeat.
// No hardware access.
#pragma once

#include <cstddef>

class TempoClock {
public:
    void Init(float sampleRate, float bpm);

    // Main loop.
    void SetBpm(float bpm);  // Clamped to kMinBpm..kMaxBpm
    void ResetPhase();       // The next Advance starts a new beat at phase 0

    // Audio callback, once per block.
    void Advance(size_t frames);

    float Bpm() const { return bpm_; }
    float SamplesPerBeat() const { return sampleRate_ * 60.0f / bpm_; }
    float BeatPhase() const { return phase_; }  // 0..1 within the current beat

    static constexpr float kMinBpm = 20.0f;
    static constexpr float kMaxBpm = 400.0f;

private:
    float          sampleRate_ = 48000.0f;
    volatile float bpm_ = 120.0f;
    volatile float phase_ = 0.0f;
    volatile bool  resetPending_ = false;
};
