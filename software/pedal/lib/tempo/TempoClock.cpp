#include "lib/tempo/TempoClock.h"

void TempoClock::Init(float sampleRate, float bpm)
{
    sampleRate_ = sampleRate;
    phase_ = 0.0f;
    resetPending_ = false;
    SetBpm(bpm);
}

void TempoClock::SetBpm(float bpm)
{
    if (bpm < kMinBpm) {
        bpm = kMinBpm;
    } else if (bpm > kMaxBpm) {
        bpm = kMaxBpm;
    }
    bpm_ = bpm;
}

void TempoClock::ResetPhase()
{
    resetPending_ = true;
}

void TempoClock::Advance(size_t frames)
{
    float phase = phase_;
    if (resetPending_) {
        resetPending_ = false;
        phase = 0.0f;
    }
    phase += (float) frames * bpm_ / (60.0f * sampleRate_);
    while (phase >= 1.0f) {
        phase -= 1.0f;
    }
    phase_ = phase;
}
