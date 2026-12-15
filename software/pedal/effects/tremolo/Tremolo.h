// Tremolo: volume modulated by an LFO, free-running or synced to the tap tempo.
//
// Name: Tremolo
// Groups: Modulation
//
// Gain swings between 1 and (1 - depth). Each cycle starts at full volume, so a synced tremolo is loudest
// on the beat (or on each 1/8, 1/16 ...). All shapes pass through a ~2 ms smoother, so the square's edges
// don't click.
//
// Parameters:
//   rate   0.1..20 Hz    Speed when sync is off
//   sync   off, 4/1 .. 1/16   One cycle per note length at the tap tempo, locked to the beat (like the LFOs'
//                        sync: lib/tempo/BeatSync.h). Overrides rate; tapping realigns it
//   depth  0..1          0 = no effect, 1 = down to silence
//   shape  sine, triangle, square
#pragma once

#include "lib/Module.h"
#include "lib/tempo/BeatSync.h"

class Tremolo : public Effect {
public:
    using Effect::Effect;

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    BeatSync sync_;
    float sampleRate_ = 48000.0f;
    float phase_ = 0.0f;         // 0..1 within the cycle
    float inc_ = 0.0f;           // Per sample
    int   shape_ = 0;
    float depth_ = 0.5f;
    float gain_ = 1.0f;          // Smoothed gain
    float smoothCoeff_ = 0.01f;  // One-pole smoother, ~2 ms
};
