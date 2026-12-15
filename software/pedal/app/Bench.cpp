#include "app/Bench.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <new>
#include <strings.h>

#include "app/Chain.h"
#include "app/Engine.h"
#include "platform/AudioIO.h"
#include "platform/Console.h"
#include "platform/Timing.h"

#ifdef PEDAL_BENCH_PITCH
#include "lib/pitch/PitchDetector.h"
#endif

// Blocks timed per reading. The pedal's cycle counter is exact, so 1 (interrupts are off for one block at a
// time); a PC's clock ticks every ~100 ns, so the PC bench tool times many blocks at once
#ifndef PEDAL_BENCH_BATCH
#define PEDAL_BENCH_BATCH 1
#endif

namespace {

constexpr size_t kSignal = 4800;  // 0.1 s, played on a loop
float signal[kSignal];

// A strummed C major (C3 E3 G3, 8 harmonics each), struck every 0.1 s and decaying: something like a guitar
void MakeChord()
{
    static bool made = false;
    if (made) return;
    made = true;
    static const float kHz[] = {130.81f, 164.81f, 196.0f};
    for (size_t i = 0; i < kSignal; i++) {
        float s = 0.0f;
        for (float f : kHz) {
            for (int h = 1; h <= 8; h++) s += sinf(6.2831853f * f * (float) h * (float) i / kSampleRate) / (float) h;
        }
        signal[i] = 0.15f * s * expf(-(float) i / (0.05f * kSampleRate));
    }
}

// cycles over frames, as a share of the CPU in hundredths of a percent, and cycles per second of audio
uint32_t CyclesPerSecond(uint64_t cycles, uint64_t frames)
{
    return frames ? (uint32_t) (cycles * (uint64_t) kSampleRate / frames) : 0;
}
void PrintPercent(uint32_t cyclesPerSecond)
{
    uint32_t hz = Timing_CpuHz();
    uint32_t pm = (uint32_t) ((uint64_t) cyclesPerSecond * 10000ull / hz);  // Hundredths of a percent
    Console_Printf("%lu.%02lu%%", (unsigned long) (pm / 100), (unsigned long) (pm % 100));
}

// ---- bench fx ----

// Blocks timed: 30 ms of audio on the pedal, whose counter is exact; the PC bench times more, to even out noise
#ifndef PEDAL_BENCH_TIMED
#define PEDAL_BENCH_TIMED 120
#endif
constexpr size_t kWarm = 20;     // Blocks run before timing: fades and smoothing settle
constexpr size_t kTimed = PEDAL_BENCH_TIMED;
constexpr size_t kMaxModuleParams = 32;

float  work[kBlockFrames * PEDAL_BENCH_BATCH];
size_t signalAt = 0;

const float *NextInput(size_t frames)
{
    if (signalAt + frames > kSignal) signalAt = 0;
    const float *p = signal + signalAt;
    signalAt += frames;
    return p;
}

Context BenchContext()
{
    static float phase = 0.0f;
    phase += (float) kBlockFrames / kSampleRate * 2.0f;  // 120 bpm
    if (phase >= 1.0f) phase -= 1.0f;
    return Context{kSampleRate, 120.0f, phase, kBlockFrames};
}

// One module, its parameters at params: cycles per second of audio, with Update() each block as the engine does
uint32_t TimeModule(Module &m, const float *params, const float *common)
{
    uint64_t cycles = 0, frames = 0;
    for (size_t b = 0; b < kWarm + kTimed; b += PEDAL_BENCH_BATCH) {
        for (size_t k = 0; k < PEDAL_BENCH_BATCH; k++) memcpy(work + k * kBlockFrames, NextInput(kBlockFrames), sizeof(float) * kBlockFrames);
        // Between the timed blocks the pedal plays on, at its own settings. Going back to these can cost extra (an
        // effect that empties its buffers when a setting changes), so one block does that first
        float settle[kBlockFrames] = {};
        AudioIO_Lock();
        m.Update(params, BenchContext());
        if (common) m.UpdateCommon(common);
        m.BenchRun(settle, kBlockFrames);
        uint32_t start = Timing_Cycles();
        for (size_t k = 0; k < PEDAL_BENCH_BATCH; k++) {
            m.Update(params, BenchContext());
            if (common) m.UpdateCommon(common);
            m.BenchRun(work + k * kBlockFrames, kBlockFrames);
        }
        uint32_t used = Timing_Cycles() - start;
        AudioIO_Unlock();
        if (b >= kWarm) {
            cycles += used;
            frames += kBlockFrames * PEDAL_BENCH_BATCH;
        }
    }
    return CyclesPerSecond(cycles, frames);
}

// The engine as the audio interrupt runs it (mod matrix, LFOs, envelopes, the chain), and the chain alone,
// both at the current settings. The chain alone is its modules' Update (each block, as the engine calls it)
// and their audio, as TimeModule times one module: so the base (the rest) doesn't count those updates again
void TimeEngine(uint32_t &engine, uint32_t &chain)
{
    size_t chainModules;
    Chain_Modules(chainModules);  // Registered first (Engine::Init), so the registry's first slots
    uint64_t cyclesEngine = 0, cyclesChain = 0, frames = 0;
    for (size_t b = 0; b < kWarm + kTimed; b += PEDAL_BENCH_BATCH) {
        const float *in[PEDAL_BENCH_BATCH];
        for (size_t k = 0; k < PEDAL_BENCH_BATCH; k++) in[k] = NextInput(kBlockFrames);
        AudioIO_Lock();
        uint32_t start = Timing_Cycles();
        for (size_t k = 0; k < PEDAL_BENCH_BATCH; k++) Engine::Process(in[k], work + k * kBlockFrames, kBlockFrames);
        uint32_t usedEngine = Timing_Cycles() - start;
        for (size_t k = 0; k < PEDAL_BENCH_BATCH; k++) memcpy(work + k * kBlockFrames, in[k], sizeof(float) * kBlockFrames);
        start = Timing_Cycles();
        for (size_t k = 0; k < PEDAL_BENCH_BATCH; k++) {
            Engine::Params().UpdateFirst(BenchContext(), chainModules);
            Chain_Process(work + k * kBlockFrames, kBlockFrames);
        }
        uint32_t usedChain = Timing_Cycles() - start;
        AudioIO_Unlock();
        if (b >= kWarm) {
            cyclesEngine += usedEngine;
            cyclesChain += usedChain;
            frames += kBlockFrames * PEDAL_BENCH_BATCH;
        }
    }
    engine = CyclesPerSecond(cyclesEngine, frames);
    chain = CyclesPerSecond(cyclesChain, frames);
}

void BenchFx()
{
    MakeChord();
    Console_Printf("bench fx: clock %lu MHz, %u-frame blocks at %u Hz\n", (unsigned long) (Timing_CpuHz() / 1000000),
                   (unsigned) kBlockFrames, (unsigned) kSampleRate);

    // First the chain as it is now (the module runs below change their settings)
    uint32_t engine, chain;
    TimeEngine(engine, chain);
    uint32_t base = engine > chain ? engine - chain : 0;
    Console_Printf("  now ");
    PrintPercent(engine);
    Console_Printf(" (%lu cycles/s): the chain ", (unsigned long) engine);
    PrintPercent(chain);
    Console_Printf(" (its modules' updates and audio) at its current settings, the rest ");
    PrintPercent(base);
    Console_Printf("\n  base ");
    PrintPercent(base);
    Console_Printf(" (%lu cycles/s): mod matrix, LFOs, envelopes, smoothing; every chain has it", (unsigned long) base);
    Console_Printf(" (module updates excluded: they are in each fx figure)\n");  // Apart: a longer line gets cut off

    // Then each module at its worst: its defaults, each parameter at its min and its max (the others at their
    // defaults), all at min, all at max. An effect is on with mix 50 % (the dry blend costs a little too)
    size_t count;
    Module *const *modules = Chain_Modules(count);
    for (size_t i = 0; i < count; i++) {
        Module &m = *modules[i];
        size_t n, nc;
        const ParamDesc *desc = m.Params(n);
        m.CommonParams(nc);
        if (n > kMaxModuleParams) n = kMaxModuleParams;
        float params[kMaxModuleParams];
        const float common[2] = {1.0f, 0.5f};
        const float *commonArg = nc >= 2 ? common : nullptr;
        for (size_t p = 0; p < n; p++) params[p] = desc[p].def;
        if (!m.BenchRun(work, 0)) continue;  // No audio

        uint32_t worst = TimeModule(m, params, commonArg), at = TimeModule(m, params, commonArg);
        if (at > worst) worst = at;
        const char *worstParam = "defaults";
        bool worstMax = false;
        for (size_t p = 0; p < n; p++) {
            for (int hi = 0; hi < 2; hi++) {
                params[p] = hi ? desc[p].max : desc[p].min;
                at = TimeModule(m, params, commonArg);
                if (at > worst) { worst = at; worstParam = desc[p].id; worstMax = hi; }
            }
            params[p] = desc[p].def;
        }
        for (int hi = 0; hi < 2; hi++) {
            for (size_t p = 0; p < n; p++) params[p] = hi ? desc[p].max : desc[p].min;
            at = TimeModule(m, params, commonArg);
            if (at > worst) { worst = at; worstParam = "all"; worstMax = hi; }
        }
        Console_Printf("  fx %s max ", m.Name());
        PrintPercent(worst);
        Console_Printf(" (%lu cycles/s, %s%s)\n", (unsigned long) worst,
                       strcmp(worstParam, "defaults") == 0 ? "" : worstParam,
                       strcmp(worstParam, "defaults") == 0 ? "at its defaults" : (worstMax ? " at max" : " at min"));
    }
    Console_Printf("ok\n");
}

#ifdef PEDAL_BENCH_PITCH

// The detector is big (its buffers) and has non-zero defaults, so a plain static one would be copied whole from
// flash at start-up (and doesn't fit there). Built at run time in zeroed RAM (.bss) instead
alignas(PitchDetector) unsigned char detectorRam[sizeof(PitchDetector)];
PitchDetector *detector = nullptr;

void BenchPitch(const char *words)
{
    PitchConfig cfg;
    char word[48];
    while (*words) {
        while (*words == ' ') words++;
        size_t n = strcspn(words, " ");
        if (n == 0) break;
        if (n >= sizeof(word)) n = sizeof(word) - 1;
        memcpy(word, words, n);
        word[n] = '\0';
        words += strcspn(words, " ");
        char *eq = strchr(word, '=');
        if (!eq) {
            Console_Printf("err bad setting '%s'\n", word);
            return;
        }
        *eq = '\0';
        if (!cfg.Set(word, eq + 1)) {
            Console_Printf("err bad setting '%s=%s'\n", word, eq + 1);
            return;
        }
    }
    MakeChord();
    if (!detector) detector = new (detectorRam) PitchDetector();
    detector->Init(kSampleRate, cfg);
    uint64_t total = 0;
    uint32_t worst = 0, frames = 0;
    for (int rep = 0; rep < 10; rep++) {
        for (size_t i = 0; i < kSignal; i++) {
            AudioIO_Lock();
            uint32_t start = Timing_Cycles();
            bool frame = detector->Push(signal[i]);
            uint32_t used = Timing_Cycles() - start;
            AudioIO_Unlock();
            total += used;
            if (used > worst) worst = used;
            if (frame) frames++;
        }
    }
    // A second of audio: total cycles over the clock is the CPU share. Integers (the console has no %f)
    uint32_t hz = Timing_CpuHz();
    uint32_t worstUs = (uint32_t) ((uint64_t) worst * 1000000ull / hz);
    const PitchDetector::Frame &held = detector->Held();
    Console_Printf("bench pitch: ");
    PrintPercent((uint32_t) total);
    Console_Printf(" of the CPU (%lu cycles per second of audio, clock %lu MHz)\n", (unsigned long) total,
                   (unsigned long) (hz / 1000000));
    Console_Printf("  slowest frame %lu cycles (%lu us); %lu frames; holding %d notes, lowest midi %d\n",
                   (unsigned long) worst, (unsigned long) worstUs, (unsigned long) frames, held.count,
                   held.count ? (int) lroundf(held.notes[0].midi) : -1);
    Console_Printf("ok\n");
}

#endif

bool Is(const char *word, const char *name)
{
    size_t n = strlen(name);
    return strncasecmp(word, name, n) == 0 && (word[n] == '\0' || word[n] == ' ');
}

}  // namespace

bool Bench_Command(const char *line)
{
    if (!Is(line, "bench")) return false;
    const char *rest = line + 5;
    while (*rest == ' ') rest++;
    if (Is(rest, "fx")) {
        BenchFx();
#ifdef PEDAL_BENCH_PITCH
    } else if (Is(rest, "pitch")) {
        BenchPitch(rest + 5);
#endif
    } else {
#ifdef PEDAL_BENCH_PITCH
        Console_Printf("err usage: bench fx | bench pitch [name=value ...]\n");
#else
        Console_Printf("err usage: bench fx (bench pitch needs make BENCH=1)\n");
#endif
    }
    return true;
}
