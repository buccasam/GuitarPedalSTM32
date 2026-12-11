#include "app/Engine.h"

#include <cmath>

#include "app/Chain.h"
#include "app/Commands.h"
#include "lib/mod/Lfo.h"

namespace {

// LEDs as parameters, so any source can be routed to them. The app reads their effective values.
class LedParams : public Module {
public:
    using Module::Module;
    const ParamDesc *Params(size_t &count) const override
    {
        static const ParamDesc kParams[] = {
            {"1", "LED 1", 0.0f, 1.0f, 0.0f, "", Curve::Linear},
            {"2", "LED 2", 0.0f, 1.0f, 0.0f, "", Curve::Linear},
        };
        count = 2;
        return kParams;
    }
    void Init(float) override {}
    void Update(const float *, const Context &) override {}
};

// Every chain starts with these, before its own setup
const char *const kCommonSetup[] = {
    "route fs2 tempo.tap",
    "route fs1 led.1",
    nullptr,
};

constexpr float kSmoothingMs = 5.0f;

ParamRegistry registry;
ModMatrix     matrix;
TempoClock    tempoClock;
LedParams     leds("led");
Lfo           lfos[] = {Lfo("lfoA"), Lfo("lfoB"), Lfo("lfoC"), Lfo("lfoD")};
Detector      detector("detect");
Envelope      envelopes[] = {Envelope("env1"), Envelope("env2")};
float         engineSampleRate = 48000.0f;
float         offsets[ParamRegistry::kMaxParams];
size_t        dropped = 0;  // Modules that didn't fit in the registry

}  // namespace

namespace Engine {

size_t DroppedModules() { return dropped; }

void Init(float sampleRate, float bpm)
{
    engineSampleRate = sampleRate;
    tempoClock.Init(sampleRate, bpm);

    size_t count;
    Module *const *modules = Chain_Modules(count);
    auto add = [](Module &m) { if (!registry.Add(m)) dropped++; };
    for (size_t i = 0; i < count; i++) add(*modules[i]);
    add(leds);
    for (Lfo &lfo : lfos) add(lfo);
    add(detector);
    for (Envelope &env : envelopes) add(env);
    registry.InitAll(sampleRate);
    matrix.Init(&registry);

    for (const char *const *line = kCommonSetup; *line; line++) Commands_Run(*line, nullptr);
    for (const char *const *line = kChainEnvelope; *line; line++) Commands_Run(*line, nullptr);
    for (const char *const *line = kChainSetup; *line; line++) Commands_Run(*line, nullptr);
}

void ControlUpdate(uint32_t nowMs, ModMatrix::TriggerHandler onTapTempo)
{
    matrix.ControlUpdate(nowMs, onTapTempo);
}

void Process(const float *in, float *out, size_t frames)
{
    tempoClock.Advance(frames);
    Context ctx = {engineSampleRate, tempoClock.Bpm(), tempoClock.BeatPhase(), frames};

    matrix.ComputeOffsets(offsets, registry.Count());
    float blockMs = 1000.0f * (float) frames / engineSampleRate;
    registry.Resolve(offsets, 1.0f - expf(-blockMs / kSmoothingMs));
    registry.UpdateAll(ctx);  // The LFOs move on here; the matrix uses their new values next block
    for (int i = 0; i < 4; i++) matrix.SetLfo(i, lfos[i].Value());
    detector.Process(in, frames);  // Reads the input before the chain changes it
    for (int i = 0; i < 2; i++) {
        envelopes[i].Process(detector.Power(), detector.Settled(), frames);
        matrix.SetEnv(i, envelopes[i].Value());
    }
    if (envelopes[0].Fired() || envelopes[1].Fired()) detector.Triggered();  // detect.reset

    if (out != in) {
        for (size_t i = 0; i < frames; i++) out[i] = in[i];
    }
    Chain_Process(out, frames);
}

ParamRegistry &Params()
{
    return registry;
}

ModMatrix &Matrix()
{
    return matrix;
}

TempoClock &Tempo()
{
    return tempoClock;
}

Detector &Detect()
{
    return detector;
}

Envelope &Env(int index)
{
    return envelopes[index];
}

}  // namespace Engine
