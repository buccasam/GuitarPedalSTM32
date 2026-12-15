// Phaser: up to eight sweeping notches, from a gentle swirl to a vocal sweep.
//
// Name: Phaser
// Groups: Modulation
// Source: DaisySP
// Upstream: https://github.com/electro-smith/DaisySP (Source/Effects/phaser.h)
// License: MIT
//
// Uses 77 KB of RAM.
//
// Parameters:
//   rate      0.05..10 Hz   How fast it sweeps
//   depth     0..1           How far
//   freq      100..4000 Hz   Where the notches are
//   feedback  0..0.95        Sharper, more vocal notches
//   poles     1..8           More stages: a thicker sound, and more CPU (each costs the same)
#pragma once

#include "Effects/phaser.h"
#include "lib/Module.h"

class DsPhaser : public Effect {
public:
    using Effect::Effect;

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    daisysp::Phaser fx_;
};
