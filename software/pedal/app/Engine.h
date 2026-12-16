// The sound engine: the chain, its parameters, the mod matrix and the tempo, with no hardware.
//
// The pedal (App.cpp) and the PC render tool both drive it the same way: Init once, then Process for
// every block. Between blocks they feed control readings into Matrix(), call ControlUpdate, and run
// commands (app/Commands).
#pragma once

#include <cstddef>

#include "lib/mod/ModMatrix.h"
#include "lib/params/ParamRegistry.h"
#include "lib/tempo/TempoClock.h"

namespace Engine {

// Registers the chain's modules plus the global ones (chain.on, its input and output gain and mix, led.1, led.2, the LFOs lfoA..lfoD, the envelopes env1, env2...), initialises them, then
// runs the common setup (FS1 turns the effects on and off, LED1 shows it; FS2 taps the tempo, LED2 flashes to it) and the chain's own setup commands.
void Init(float sampleRate, float bpm);

// Modules Init couldn't register (the registry was full): 0 when the chain fits
size_t DroppedModules();

// Main loop ("startup" command): back to what the pedal starts with at power-up. All: every parameter to its
// default and no routes, then the start-up lines as Init runs them. Triggers: only the envelopes' trigger
// settings (envN.measure, level, rearm, dlevel, drearm, window, floor, reset) from the start-up lines. Preset:
// everything but those, which keep their values (the web app's preset and trigger file split the same way).
// Footswitch latch states and the tempo carry on (unless the start-up lines set them).
enum class StartupPart { All, Triggers, Preset };
void Startup(StartupPart part);

// Main loop: applies knob/switch routes and fires triggers (see ModMatrix::ControlUpdate).
void ControlUpdate(uint32_t nowMs, ModMatrix::TriggerHandler onTapTempo);

// Audio, one block: advance the tempo, apply modulation and smoothing, update every module, run the
// chain. frames <= kMaxBlockFrames. in and out may be the same buffer.
void Process(const float *in, float *out, size_t frames);

// Main loop: runs the chain's pitch detector on the input the audio side has queued (nothing without one).
// Call it at least every 80 ms; the render tool calls it after each block.
void PitchUpdate();

ParamRegistry &Params();
ModMatrix     &Matrix();
TempoClock    &Tempo();
int            LfoCount();       // The chain's LFOs (lfoA...) and input envelopes (env1...): app/Chain.h
int            EnvelopeCount();
float          LevelDb();        // The input's loudest RMS since the last call, for meters (-120: no envelopes)
float          EnvValue(int index);  // Envelope 0 (env1) to EnvelopeCount() - 1: its output, 0..1
int            EnvStage(int index);  // ... and its stage: 0 idle, 1 attack, 2 hold, 3 release
bool           EnvTriggerOn(int index);  // ... and whether its trigger is on
bool           HasSource(ModSource s);  // False for an LFO or envelope this chain doesn't have

}  // namespace Engine
