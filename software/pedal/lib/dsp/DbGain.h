// DbGain: a level in dB as a linear gain, worked out again only when the dB value changes.
//
// Modules get their parameters every block (Update), and powf costs hundreds of cycles on the pedal's
// Cortex-M7: a few per block in every module added up to a good share of the CPU (bench fx, five_band_clip).
// A set value arrives exactly (ParamRegistry), so an unchanged level is the same float and costs nothing.
#pragma once

#include <cmath>  // INFINITY

class DbGain {
public:
    // muteBelow: at or below this many dB, silence (a mixer's -60 dB is "off")
    explicit DbGain(float muteBelow = -INFINITY) : muteBelow_(muteBelow) {}

    float operator()(float db) { return valid_ && db == db_ ? gain_ : Set(db); }

private:
    float Set(float db);  // Out of line: one copy of the powf call for every module

    float muteBelow_;
    float db_ = 0.0f, gain_ = 1.0f;
    bool  valid_ = false;
};
