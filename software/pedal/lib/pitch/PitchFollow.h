// What an effect that follows the notes played (effects/synth) reads each block, through Context::pitch.
// Filled by the chain's pitch detector (app/ChainPitch.h), which only exists when the chain declares pitch
// settings (CHAIN_PITCH in app/Chain.h).
#pragma once

#include "lib/pitch/PitchDetector.h"

struct PitchFollow {
    const PitchDetector::Frame *held = nullptr;  // The latest steady frame (Held()): notes, lowest first, and the lead
    int  voices = 1;                             // Notes at most: 1 for one note, maxnotes for chords
    bool poly = false;
};
