// The sound engine: the chain, its parameters and the tempo, with no hardware.
//
// The pedal (App.cpp) and the PC render tool both drive it the same way: Init once, then Process for
// every block, and change parameters and tempo between blocks.
#pragma once

#include <cstddef>

#include "lib/params/ParamRegistry.h"
#include "lib/tempo/TempoClock.h"

namespace Engine {

// Registers the chain's modules and initialises them.
void Init(float sampleRate, float bpm);

// One block: advance the tempo, hand every module its parameters, run the chain.
// frames <= kMaxBlockFrames. in and out may be the same buffer.
void Process(const float *in, float *out, size_t frames);

ParamRegistry &Params();
TempoClock    &Tempo();

}  // namespace Engine
