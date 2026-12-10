#include "app/Engine.h"

#include "app/Chain.h"
#include "lib/params/ParamText.h"

#include <cstring>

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

    // The chain's own starting values: "<id> <value>"
    for (const char *const *line = kChainSetup; *line; line++) {
        char id[48];
        const char *space = strchr(*line, ' ');
        if (!space || (size_t) (space - *line) >= sizeof(id)) continue;
        memcpy(id, *line, (size_t) (space - *line));
        id[space - *line] = '\0';
        int index = registry.Find(id);
        float value;
        if (index >= 0 && ParseParamValue(registry.Desc(index), space + 1, &value)) {
            registry.Set(index, value);
        }
    }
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
