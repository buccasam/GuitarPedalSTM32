// Flinch: momentary tempo-synced stutter.
//
// Name: Flinch
// Groups: Rhythm & Loop
//
// While `hold` is 1, the last division played before it went to 1 (a semiquaver by default) is frozen and
// retriggered every division. When `hold` is 0 the input passes straight through. The tempo comes from
// the TempoClock (Context::bpm); a tempo or division change takes effect on the next hold.
//
// Parameters:
//   hold  0/1          Stutter while 1 (normally routed from a footswitch)
//   duty  10..200 %    How much of each division a repeat plays. <100: gated, 100: back to back,
//                      >100: each repeat runs on and crossfades into the next
//   div   1/4..1/32    Repeat length, in beats
//   edge  0.5..10 ms   Length of the S-curve fades at the edges of each repeat, and of the
//                      dry <-> stutter crossfade when hold changes
//
// A slice is at most 500 ms, so long divisions at slow tempos are cut short. Uses ~450 KB of RAM.
#pragma once

#include <cstdint>

#include "lib/Module.h"

class Flinch : public Effect {
public:
    using Effect::Effect;

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    float ProcessSample(float in);
    void  SetDuty(uint32_t duty);

    static constexpr uint32_t kSliceMax    = 24000;  // 500 ms at 48 kHz
    static constexpr uint32_t kHistorySize = 65536;  // Power of 2. Must hold 2 x kSliceMax

    float    sampleRate_ = 48000.0f;
    uint32_t sliceCap_ = kSliceMax;  // 500 ms at the actual sample rate, at most kSliceMax

    // Settings, from Update
    bool     held_ = false;
    uint32_t sliceLenSetting_ = 0;  // One division in samples at the current tempo
    uint32_t duty_ = 0;
    float    gain_ = 1.0f;          // Volume compensation for the duty
    uint32_t edge_ = 144;           // Edge fade length in samples
    float    lastBpm_ = 0.0f;       // Inputs of sliceLenSetting_, to recompute only on change
    int      lastDiv_ = -1;

    // Audio state
    float    history_[kHistorySize];
    uint32_t writePos_ = 0;
    float    slice_[2 * kSliceMax];   // The frozen slice: the division before the press, then the one after
    bool     wasHeld_ = false;
    bool     frozen_ = false;         // Stutter playing (including the release crossfade)
    bool     repeated_ = false;       // At least one repeat has finished, so a previous one can still be running on
    uint32_t captureStart_ = 0;       // History position of the slice start
    uint32_t sliceLen_ = 0;           // Division length latched at the press
    uint32_t filled_ = 0;             // Samples since the press copied into slice_ (up to sliceLen_)
    uint32_t pos_ = 0;                // Position in the current repeat
    uint32_t mixPos_ = 0;             // Dry/stutter crossfade: 0 = dry, edge_ = all stutter
};
