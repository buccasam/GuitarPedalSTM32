// Chopper: cuts the sound into rhythms: a bar-long pattern of notes and rests at the tap tempo.
//
// Name: Chopper
// Groups: Rhythm & Loop, Modulation
// Source: DaisySeedProjects
// Upstream: https://github.com/bkshepherd/DaisySeedProjects (Software/GuitarPedal/Effect-Modules/Chopper/chopper.cpp)
// License: MIT (rewritten for this engine)
//
// Parameters:
//   pattern  1..14                  Which rhythm (kPatterns, in the .cpp)
//   speed    half, normal, double   Against the tap tempo
//   duty     0.05..1                How much of each note sounds: short is staccato
//   depth    0..1                   How quiet it is between
#pragma once

#include "lib/Module.h"
#include "lib/tempo/BeatSync.h"

class BkChopper : public Effect {
public:
    using Effect::Effect;

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    BeatSync sync_;
    float    sampleRate_ = 48000.0f;
    float    phase_ = 0.0f, inc_ = 0.0f;  // 0..1 in the bar
    int      pattern_ = 0;
    float    duty_ = 0.6f, depth_ = 1.0f;
    float    gain_ = 1.0f, smooth_ = 0.01f;  // Softens the edges, so they don't click
};
