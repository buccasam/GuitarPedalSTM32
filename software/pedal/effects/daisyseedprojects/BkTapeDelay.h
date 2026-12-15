// Tape Delay: an echo machine with three heads and a worn tape: wow, flutter, dropouts, darker at each repeat.
//
// Name: Tape Delay
// Groups: Delay, Tape & Lo-Fi
// Source: DaisySeedProjects
// Upstream: https://github.com/bkshepherd/DaisySeedProjects (Software/GuitarPedal/Effect-Modules/tape_delay_module.cpp)
// License: MIT (rewritten for this engine)
//
// Set mix to 0.5 or less: at 1 only the repeats sound. Uses 512 KB of RAM.
//
// Parameters:
//   time     50..1700 ms   The middle head's delay
//   repeats  0..1          At full, they barely fade
//   heads    1, 2, 3, 1+2, 2+3, 1+3   At half, once and one and a half times the delay
//   flutter  0..1          How unsteady the tape runs
//   age      0..1          Duller
//   bias     0..1          How hard the tape is driven
//   wear     0..1          Dropouts and creases
//   lowcut   20..350 Hz    Thins out the repeats
#pragma once

#include <cstdint>

#include "lib/Module.h"
#include "lib/dsp/DelayLine.h"

class BkTapeDelay : public Effect {
public:
    using Effect::Effect;

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    static float Noise(float at);
    float Random();

    DelayLine<131072> tape_;  // 2.7 s
    float    sampleRate_ = 48000.0f;
    float    delay_ = 0.0f, delayTarget_ = 19200.0f;  // Samples
    float    headA_ = 1.0f, headB_ = 1.0f;            // Times the delay
    float    feedback_ = 0.4f, drive_ = 1.0f, wear_ = 0.0f;
    float    wowRate_ = 0.0f, flutterRate_ = 0.0f, wowDepth_ = 0.0f, flutterDepth_ = 0.0f;
    float    wowAt_ = 0.0f, flutterAt_ = 0.0f;
    float    lowpass_ = 1.0f, highpass_ = 0.01f, age_ = -1.0f, lowcut_ = -1.0f;
    float    low_ = 0.0f, high_ = 0.0f;
    float    dropLeft_ = 0.0f, dropTo_ = 1.0f, drop_ = 1.0f;        // A dropout: samples left, its level
    float    creaseLeft_ = 0.0f, creaseTo_ = 0.0f, crease_ = 0.0f;  // A crease: samples left, how far it pulls
    uint32_t random_ = 1;
};
