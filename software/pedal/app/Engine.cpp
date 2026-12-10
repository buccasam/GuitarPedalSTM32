#include "app/Engine.h"

#include "app/Chain.h"

namespace {

ParamRegistry registry;
TempoClock    tempoClock;
float         engineSampleRate = 48000.0f;

}  // namespace

namespace Engine {

void Init(float sampleRate, float bpm)
{
    engineSampleRate = sampleRate;
    tempoClock.Init(sampleRate, bpm);

    size_t count;
    Module *const *modules = Chain_Modules(count);
    for (size_t i = 0; i < count; i++) {
        registry.Add(*modules[i]);
    }
    registry.InitAll(sampleRate);
}

void Process(const float *in, float *out, size_t frames)
{
    tempoClock.Advance(frames);
    Context ctx = {engineSampleRate, tempoClock.Bpm(), tempoClock.BeatPhase()};
    registry.UpdateAll(ctx);

    if (out != in) {
        for (size_t i = 0; i < frames; i++) out[i] = in[i];
    }
    Chain_Process(out, frames);
}

ParamRegistry &Params()
{
    return registry;
}

TempoClock &Tempo()
{
    return tempoClock;
}

}  // namespace Engine
