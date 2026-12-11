// The sound engine: the chain, its parameters, the mod matrix and the tempo, with no hardware.
//
// The pedal (App.cpp) and the PC render tool both drive it the same way: Init once, then Process for
// every block. Between blocks they feed control readings into Matrix(), call ControlUpdate, and run
// commands (app/Commands).
#pragma once

#include <cstddef>

#include "lib/mod/Detector.h"
#include "lib/mod/Envelope.h"
#include "lib/mod/ModMatrix.h"
#include "lib/params/ParamRegistry.h"
#include "lib/tempo/TempoClock.h"

namespace Engine {

// Registers the chain's modules plus the global ones (led.1, led.2, the LFOs lfoA..lfoD, the input detector and envelopes detect, env1, env2), initialises them, then
// runs the common setup (FS2 taps the tempo, LED1 follows FS1) and the chain's own setup commands.
void Init(float sampleRate, float bpm);

// Modules Init couldn't register (the registry was full): 0 when the chain fits
size_t DroppedModules();

// Main loop: applies knob/switch routes and fires triggers (see ModMatrix::ControlUpdate).
void ControlUpdate(uint32_t nowMs, ModMatrix::TriggerHandler onTapTempo);

// Audio, one block: advance the tempo, apply modulation and smoothing, update every module, run the
// chain. frames <= kMaxBlockFrames. in and out may be the same buffer.
void Process(const float *in, float *out, size_t frames);

ParamRegistry &Params();
ModMatrix     &Matrix();
TempoClock    &Tempo();
Detector      &Detect();       // The input level, shared by the envelopes: for the watch line and the web app
Envelope      &Env(int index);  // Envelope 0 (env1) or 1 (env2)

}  // namespace Engine
