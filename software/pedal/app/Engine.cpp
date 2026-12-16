#include "app/Engine.h"

#include <cmath>
#include <cstring>

#include "app/Chain.h"
#include "app/Commands.h"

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

// All the chain's effects on or off, as one: what FS1 does unless a preset says otherwise. Off, the guitar goes through
// as it came and the chain isn't processed. (The bypass relay stays on: the sound always goes through here.)
class ChainSwitch : public Module {
public:
    using Module::Module;
    const ParamDesc *Params(size_t &count) const override
    {
        static const ParamDesc kParams[] = {{"on", "All effects", 0.0f, 1.0f, 1.0f, "", Curve::Stepped}};
        count = 1;
        return kParams;
    }
    void Init(float sampleRate) override { step_ = 1000.0f / (kFadeMs * sampleRate); }
    void Update(const float *params, const Context &) override
    {
        on_ = params[0] >= 0.5f;
        if (!primed_) wet_ = on_ ? 1.0f : 0.0f;  // Starts where it's set, with no fade
        primed_ = true;
    }
    bool On() const { return on_; }

    void Run(float *buf, size_t frames)
    {
        const float target = on_ ? 1.0f : 0.0f;
        if (wet_ == target) {
            if (on_) Chain_Process(buf, frames);
            return;
        }
        float dry[kMaxBlockFrames];
        for (size_t i = 0; i < frames; i++) dry[i] = buf[i];
        Chain_Process(buf, frames);
        for (size_t i = 0; i < frames; i++) {
            wet_ = on_ ? fminf(wet_ + step_, 1.0f) : fmaxf(wet_ - step_, 0.0f);
            buf[i] = dry[i] + (buf[i] - dry[i]) * wet_;
        }
    }

private:
    static constexpr float kFadeMs = 5.0f;
    float step_ = 1.0f, wet_ = 1.0f;
    bool  on_ = true, primed_ = false;
};

// Every chain starts with these, before its own setup: FS1 turns the effects on and off and LED 1 shows it; FS2 taps
// the tempo and LED 2 flashes to it
const char *const kCommonSetup[] = {
    "route fs2 tempo.tap",
    "route fs1 chain.on trigger",
    "route engaged led.1 range 0 1",
    "route beat led.2 range 0 1",
    nullptr,
};

constexpr float kSmoothingMs = 5.0f;

ParamRegistry registry;
ModMatrix     matrix;
TempoClock    tempoClock;
LedParams     leds("led");
ChainSwitch   chainSwitch("chain");
constexpr float kBeatFlash = 0.2f;  // How much of each beat the `beat` source is on for
float         engineSampleRate = 48000.0f;
float         offsets[ParamRegistry::kMaxParams];
size_t        dropped = 0;  // Modules that didn't fit in the registry

}  // namespace

namespace Engine {

size_t DroppedModules() { return dropped; }
void   PitchUpdate() { Chain_Pitch().Update(); }
int    LfoCount() { return Chain_Modulation().LfoCount(); }
int    EnvelopeCount() { return Chain_Modulation().EnvelopeCount(); }
float  LevelDb() { return Chain_Modulation().LevelDb(); }
float  EnvValue(int index) { return Chain_Modulation().EnvValue(index); }
int    EnvStage(int index) { return Chain_Modulation().EnvStage(index); }
bool   EnvTriggerOn(int index) { return Chain_Modulation().EnvTriggerOn(index); }

bool HasSource(ModSource s)
{
    if (s >= ModSource::LfoA && s <= ModSource::LfoH) return (int) s - (int) ModSource::LfoA < LfoCount();
    if (s >= ModSource::Env1 && s <= ModSource::Env4) return (int) s - (int) ModSource::Env1 < EnvelopeCount();
    return s < ModSource::Count;
}

void Init(float sampleRate, float bpm)
{
    engineSampleRate = sampleRate;
    tempoClock.Init(sampleRate, bpm);

    size_t count;
    Module *const *modules = Chain_Modules(count);
    auto add = [](Module &m) { if (!registry.Add(m)) dropped++; };
    for (size_t i = 0; i < count; i++) add(*modules[i]);
    add(chainSwitch);
    add(leds);
    Chain_Modulation().Register(add);  // The chain's LFOs, then its envelopes (and their shared input detector)
    Chain_Pitch().Init(sampleRate, kChainPitch);
    registry.InitAll(sampleRate);
    matrix.Init(&registry);

    for (const char *const *line = kCommonSetup; *line; line++) Commands_Run(*line, nullptr);
    for (const char *const *line = kChainEnvelope; *line; line++) Commands_Run(*line, nullptr);
    for (const char *const *line = kChainSetup; *line; line++) Commands_Run(*line, nullptr);
}

namespace {

// An envelope's trigger setting (the trigger file's: tools/web/js/files.js TRIGGER_KEYS), by full id: env1.level
bool IsTriggerParam(const char *id)
{
    static const char *const kKeys[] = {"measure", "level", "rearm", "dlevel", "drearm", "window", "floor", "reset"};
    if (strncmp(id, "env", 3) != 0) return false;
    const char *dot = strchr(id, '.');
    if (!dot) return false;
    for (const char *k : kKeys) {
        if (strcmp(dot + 1, k) == 0) return true;
    }
    return false;
}

// A "set <id> <value>" line's id, copied into buf; false for any other line
bool SetLineId(const char *line, char *buf, size_t size)
{
    if (strncmp(line, "set ", 4) != 0) return false;
    const char *id = line + 4;
    size_t n = strcspn(id, " ");
    if (n == 0 || n >= size) return false;
    memcpy(buf, id, n);
    buf[n] = '\0';
    return true;
}

void RunLines(const char *const *lines)
{
    for (; *lines; lines++) Commands_Run(*lines, nullptr);
}

}  // namespace

void Startup(StartupPart part)
{
    char id[48];
    if (part == StartupPart::Triggers) {
        for (const char *const *line = kChainEnvelope; *line; line++) {
            if (SetLineId(*line, id, sizeof(id)) && IsTriggerParam(id)) Commands_Run(*line, nullptr);
        }
        return;
    }
    // The preset alone: the trigger settings as they are now, put back afterwards
    static float kept[ParamRegistry::kMaxParams];
    for (size_t i = 0; i < registry.Count(); i++) kept[i] = registry.Get((int) i);
    for (size_t i = 0; i < registry.Count(); i++) registry.Set((int) i, registry.Desc((int) i).def);
    Commands_Run("unroute all", nullptr);
    RunLines(kCommonSetup);
    RunLines(kChainEnvelope);
    RunLines(kChainSetup);
    if (part == StartupPart::Preset) {
        for (size_t i = 0; i < registry.Count(); i++) {
            registry.FullId((int) i, id, sizeof(id));
            if (IsTriggerParam(id)) registry.Set((int) i, kept[i]);
        }
    }
}

void ControlUpdate(uint32_t nowMs, ModMatrix::TriggerHandler onTapTempo)
{
    matrix.ControlUpdate(nowMs, onTapTempo);
}

void Process(const float *in, float *out, size_t frames)
{
    tempoClock.Advance(frames);
    Chain_Pitch().Push(in, frames);  // The detector itself runs in the main loop (PitchUpdate)
    Context ctx = {engineSampleRate, tempoClock.Bpm(), tempoClock.BeatPhase(), frames, matrix.Sources(),
                   Chain_Pitch().Follow()};

    matrix.SetLevel(ModSource::Engaged, chainSwitch.On() ? 1.0f : 0.0f);
    matrix.SetLevel(ModSource::Beat, tempoClock.BeatPhase() < kBeatFlash ? 1.0f : 0.0f);
    matrix.ComputeOffsets(offsets, registry.Count());
    float blockMs = 1000.0f * (float) frames / engineSampleRate;
    registry.Resolve(offsets, 1.0f - expf(-blockMs / kSmoothingMs));
    registry.UpdateAll(ctx);  // The LFOs move on here; the matrix uses their new values next block
    Chain_Modulation().Process(in, frames, matrix);  // LFOs into the matrix; the envelopes read the input first

    if (out != in) {
        for (size_t i = 0; i < frames; i++) out[i] = in[i];
    }
    chainSwitch.Run(out, frames);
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

}  // namespace Engine
