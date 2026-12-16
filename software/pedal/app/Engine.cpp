#include "app/Engine.h"

#include <cmath>
#include <cstring>

#include "app/Chain.h"
#include "app/Commands.h"
#include "lib/dsp/DbGain.h"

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

// What goes around the whole chain. The triggers, the envelopes and the pitch detector read the guitar first, as it came:
//
//   guitar -> input gain -+-> the chain's effects -+-> mix -> output gain
//                         +------------------------+
//
// `on` is all of it on or off at once: what FS1 does unless a preset says otherwise. Off, the guitar goes through as it
// came, with neither gain. (The bypass relay stays on: the sound always goes through here.) At the defaults (0 dB, all
// effects) it costs next to nothing, and off or with no effects in the mix, the chain isn't processed at all.
class ChainFrame : public Module {
public:
    using Module::Module;
    const ParamDesc *Params(size_t &count) const override
    {
        static const ParamDesc kParams[] = {
            {"on", "All effects", 0.0f, 1.0f, 1.0f, "", Curve::Stepped},
            {"input", "Input gain", -24.0f, 24.0f, 0.0f, "dB", Curve::Linear},
            {"mix", "Mix", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
            {"output", "Output gain", -24.0f, 24.0f, 0.0f, "dB", Curve::Linear},
        };
        count = sizeof(kParams) / sizeof(kParams[0]);
        return kParams;
    }
    void Init(float sampleRate) override { step_ = 1000.0f / (kFadeMs * sampleRate); }
    void Update(const float *params, const Context &) override
    {
        on_ = params[0] >= 0.5f;
        input_.to = inputDb_(params[1]);
        mix_.to = params[2];
        output_.to = outputDb_(params[3]);
        if (primed_) return;
        primed_ = true;  // Starts where it's set, with no fade
        engaged_ = on_ ? 1.0f : 0.0f;
        Settle();
    }
    bool On() const { return on_; }

    // frames: at most kMaxBlockFrames
    void Run(float *buf, size_t frames)
    {
        const float target = on_ ? 1.0f : 0.0f;
        if (engaged_ == target) {
            if (on_) RunOn(buf, frames);
            else Settle();
            return;
        }
        float raw[kMaxBlockFrames];
        for (size_t i = 0; i < frames; i++) raw[i] = buf[i];
        RunOn(buf, frames);
        for (size_t i = 0; i < frames; i++) {
            engaged_ = on_ ? fminf(engaged_ + step_, 1.0f) : fmaxf(engaged_ - step_, 0.0f);
            buf[i] = raw[i] + (buf[i] - raw[i]) * engaged_;
        }
    }

private:
    // A level that moves to its new value across a block, so turning it doesn't click
    struct Glide {
        float now = 1.0f, to = 1.0f;
        bool  At(float v) const { return now == v && to == v; }
        void  Apply(float *buf, size_t frames)
        {
            if (At(1.0f)) return;
            const float step = (to - now) / (float) frames;
            for (size_t i = 0; i < frames; i++) buf[i] *= (now += step);
            now = to;
        }
    };

    void Settle()
    {
        input_.now = input_.to;
        mix_.now = mix_.to;
        output_.now = output_.to;
    }

    void RunOn(float *buf, size_t frames)
    {
        input_.Apply(buf, frames);
        if (mix_.At(1.0f)) {
            Chain_Process(buf, frames);  // No dry copy needed
        } else if (!mix_.At(0.0f)) {
            float dry[kMaxBlockFrames];
            for (size_t i = 0; i < frames; i++) dry[i] = buf[i];
            Chain_Process(buf, frames);
            const float step = (mix_.to - mix_.now) / (float) frames;
            for (size_t i = 0; i < frames; i++) buf[i] = dry[i] + (buf[i] - dry[i]) * (mix_.now += step);
            mix_.now = mix_.to;
        }
        output_.Apply(buf, frames);
    }

    static constexpr float kFadeMs = 5.0f;
    DbGain inputDb_, outputDb_;
    Glide  input_, mix_, output_;
    float  step_ = 1.0f, engaged_ = 1.0f;
    bool   on_ = true, primed_ = false;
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
ChainFrame    chainFrame("chain");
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
    add(chainFrame);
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

    matrix.SetLevel(ModSource::Engaged, chainFrame.On() ? 1.0f : 0.0f);
    matrix.SetLevel(ModSource::Beat, tempoClock.BeatPhase() < kBeatFlash ? 1.0f : 0.0f);
    matrix.ComputeOffsets(offsets, registry.Count());
    float blockMs = 1000.0f * (float) frames / engineSampleRate;
    registry.Resolve(offsets, 1.0f - expf(-blockMs / kSmoothingMs));
    registry.UpdateAll(ctx);  // The LFOs move on here; the matrix uses their new values next block
    Chain_Modulation().Process(in, frames, matrix);  // LFOs into the matrix; the envelopes read the input first

    if (out != in) {
        for (size_t i = 0; i < frames; i++) out[i] = in[i];
    }
    chainFrame.Run(out, frames);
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
