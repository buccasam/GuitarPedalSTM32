// The building blocks of a chain. Anything with parameters is a Module:
//
//   Effect  1 in -> 1 out, in place (clipper, filter, Flinch). Gets `on` and `mix` parameters for free.
//   Source  0 in -> 1 out (oscillator)
//   Mixer   2 in -> 1 out (lib/dsp/Mixer.h)
//
// A module never sees knobs, footswitches or the UART: only its parameter values, once per block in
// Update(). Who sets them (a knob, an LFO, the web app, a preset) is not its business.
//
// Each instance has a name, which prefixes its parameter ids, so a chain can hold two of the same kind
// ("lpf1.freq", "lpf2.freq").
//
// No hardware access: everything here also builds on a PC (tools/render).
#pragma once

#include <cstddef>

#include "lib/params/ParamDesc.h"

// Marks a function that seldom runs (set-up, once a block or less): GCC builds it for size, not speed. Flash is
// the pedal's tightest resource (128 KB); keep it off anything run per sample.
#define PEDAL_COLD __attribute__((cold))

// Largest block any Process() call gets. The pedal uses 12 frames.
constexpr size_t kMaxBlockFrames = 64;

struct PitchFollow;  // lib/pitch/PitchFollow.h

// Filled in by the engine once per block.
struct Context {
    float sampleRate;
    float bpm;        // From the one TempoClock
    float beatPhase;  // 0..1 within the current beat
    size_t frames;    // Frames in the block about to be processed
    const volatile float *sources = nullptr;  // The mod sources' values, by ModSource (lib/mod/ModMatrix.h): env1...
    const PitchFollow    *pitch = nullptr;    // The notes played, if the chain has a pitch detector (CHAIN_PITCH)
};

class Module {
public:
    explicit Module(const char *name) : name_(name) {}

    const char *Name() const { return name_; }

    // The module's own parameters, as a static array. Values arrive in Update() in this order.
    virtual const ParamDesc *Params(size_t &count) const = 0;

    // Called once before audio starts. Set up state; don't allocate afterwards.
    virtual void Init(float sampleRate) = 0;

    // Called once per block, before any Process(), with the current values of Params().
    virtual void Update(const float *params, const Context &ctx) = 0;

    // Parameters that every module of a kind has (Effect: on, mix). Used by the registry; module
    // authors don't override these.
    virtual const ParamDesc *CommonParams(size_t &count) const { count = 0; return nullptr; }
    virtual void UpdateCommon(const float *) {}

    // For the CPU bench (app/Bench.h): process buf once, as a chain would (an effect in place, a source
    // writing into it, a mixer with buf on every input). False for modules with no audio (LFOs, LEDs).
    virtual bool BenchRun(float *, size_t) { return false; }

protected:
    ~Module() = default;  // Modules are static objects, never deleted through a base pointer

private:
    const char *name_;
};

class Effect : public Module {
public:
    using Module::Module;

    // What the chain calls: runs Process() and blends the result with the dry signal according to
    // `on` and `mix`, with a short fade when either changes. When the effect is off and the fade has
    // finished, Process() isn't called at all, so a bypassed effect costs nothing.
    void Run(float *buf, size_t frames);

    const ParamDesc *CommonParams(size_t &count) const override;
    void UpdateCommon(const float *params) override;
    bool BenchRun(float *buf, size_t frames) override { Run(buf, frames); return true; }

protected:
    // Implement this: turn buf (dry input) into the fully wet output, in place.
    virtual void Process(float *buf, size_t frames) = 0;

private:
    float target_ = 1.0f;  // Wet amount wanted: mix, or 0 when off
    float wet_ = 1.0f;     // Wet amount at the end of the last block
    bool  primed_ = false; // The first update starts at the target, so an effect that starts off never fades out
};

class Source : public Module {
public:
    using Module::Module;

    // Write frames samples of signal into out.
    virtual void Process(float *out, size_t frames) = 0;

    bool BenchRun(float *buf, size_t frames) override { Process(buf, frames); return true; }
};
