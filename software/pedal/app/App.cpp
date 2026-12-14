#include "app/App.h"

#include "app/Chain.h"
#include "app/Commands.h"
#include "app/Engine.h"
#include "app/Remote.h"
#include "lib/tempo/TapTempo.h"
#include "platform/AudioIO.h"
#include "platform/Console.h"
#include "platform/Controls.h"
#include "platform/Footswitch.h"
#include "platform/Leds.h"
#include "platform/Relay.h"
#include "platform/Timing.h"
#include "platform/Toggle.h"

namespace {

constexpr float    kDefaultBpm = 100.0f;  // Used until a footswitch routed to tempo.tap has been tapped twice
constexpr float    kKnobSmoothing = 0.1f; // One-pole per 1 ms tick: ~10 ms, hides ADC noise
constexpr uint32_t kSettleMs = 30;        // Wait for the first ADC scans before the knobs take over

Footswitch fs1, fs2;
Toggle     tog1, tog2;
TapTempo   tapTempo;  // Measures taps; the engine's TempoClock plays at the result

float    knobs[kControlCount];  // Smoothed, 0..1; the last one is the expression input
bool     controlsLive = false;  // The knobs have been read and picked up
uint32_t lastTick = 0;

// CPU meter: cycles spent in the engine, read and reset by App_CpuLoad
volatile uint32_t cpuMaxCycles = 0;
volatile uint64_t cpuTotalCycles = 0;
volatile uint32_t cpuBlocks = 0;

// Audio interrupt: every 12 frames
void ProcessAudio(const float *in, float *out, size_t frames)
{
    uint32_t start = Timing_Cycles();
    Engine::Process(in, out, frames);
    uint32_t used = Timing_Cycles() - start;
    if (used > cpuMaxCycles) cpuMaxCycles = used;
    cpuTotalCycles = cpuTotalCycles + used;
    cpuBlocks = cpuBlocks + 1;
}

}  // namespace

void App_CpuLoad(float *average, float *peak)
{
    // Cycles available per block: the CPU clock times the block's duration
    float budget = (float) Timing_CpuHz() * (float) kBlockFrames / kSampleRate;

    AudioIO_Lock();
    uint32_t maxCycles = cpuMaxCycles;
    uint64_t total = cpuTotalCycles;
    uint32_t blocks = cpuBlocks;
    cpuMaxCycles = 0;
    cpuTotalCycles = 0;
    cpuBlocks = 0;
    AudioIO_Unlock();

    *average = blocks ? 100.0f * (float) total / (float) blocks / budget : 0.0f;
    *peak = 100.0f * (float) maxCycles / budget;
}

namespace {

// A footswitch routed to tempo.tap was pressed
void OnTapTempo(ModSource src, int /*dest*/)
{
    // A press from the hardware is timed from its first edge; one sent over UART ("source fs2 1") from now
    Footswitch &fs = (src == ModSource::Fs1) ? fs1 : fs2;
    uint32_t edge = fs.Down() ? fs.EdgeCycles() : Timing_Cycles();
    Engine::Tempo().ResetPhase();  // Each tap is on the beat
    if (tapTempo.Tap(Timing_Millis(), edge)) {
        Engine::Tempo().SetBpm(tapTempo.Bpm());  // Effects pick it up on the next block
        Console_Write("@");
        Commands_PrintTempo(Console_Write);
    }
}

void ReadFootswitch(Footswitch &fs, ModSource src, const char *name, uint32_t now)
{
    if (fs.Update(now)) {
        Engine::Matrix().SetSource(src, fs.Down() ? 1.0f : 0.0f);
        Console_Printf("@%s %d\n", name, fs.Down() ? 1 : 0);
    }
}

void ReadToggle(Toggle &tog, ModSource src, const char *name, uint32_t now)
{
    if (tog.Update(now) || !controlsLive) {
        Engine::Matrix().SetSource(src, 0.5f * (float) tog.Position());
        if (controlsLive) Console_Printf("@%s %d\n", name, tog.Position());
    }
}

// Every millisecond: feed every control into the mod matrix and apply the routes
void ControlTick(uint32_t now)
{
    ModMatrix &matrix = Engine::Matrix();

    if (!controlsLive && now < kSettleMs) return;
    for (size_t i = 0; i < kControlCount; i++) {
        float raw = (float) Controls_Raw(i) * (1.0f / 65535.0f);
        knobs[i] = controlsLive ? knobs[i] + kKnobSmoothing * (raw - knobs[i]) : raw;
        matrix.SetSource(i < 6 ? (ModSource) i : ModSource::Exp, knobs[i]);
    }
    ReadFootswitch(fs1, ModSource::Fs1, "fs1", now);
    ReadFootswitch(fs2, ModSource::Fs2, "fs2", now);
    ReadToggle(tog1, ModSource::Tog1, "tog1", now);
    ReadToggle(tog2, ModSource::Tog2, "tog2", now);

    if (!controlsLive) {
        matrix.PickAll();  // At power-up the knobs are the truth
        controlsLive = true;
    }
    Engine::ControlUpdate(now, OnTapTempo);

    ParamRegistry &params = Engine::Params();
    static const int led1 = params.Find("led.1"), led2 = params.Find("led.2");
    Leds_Set(Led::Led1, params.Effective(led1) > 0.5f);
    Leds_Set(Led::Led2, params.Effective(led2) > 0.5f);
}

}  // namespace

void App_Init()
{
    Controls_Start();
    Relay_Init();  // Off until the codec is running; switched on below and left on
    Engine::Init(kSampleRate, kDefaultBpm);  // Before audio starts: ProcessAudio runs it
    AudioIO_Start(ProcessAudio);

    Console_Init();
    Timing_Init();
    tapTempo.Init(Timing_CpuHz());
    Relay_Set(true, Timing_Millis());  // Audio always goes through the codec

    fs1.Init(FootswitchId::Fs1);
    fs2.Init(FootswitchId::Fs2);
    tog1.Init(ToggleId::Tog1);
    tog2.Init(ToggleId::Tog2);

    Console_Printf("\n\n=== GuitarPedalSTM32, chain '%s' ===\n", kChainName);
    if (Engine::DroppedModules()) {
        Console_Printf("err %u modules left out: the chain has too many modules or parameters\n",
                       (unsigned) Engine::DroppedModules());
    }
    Console_Write("Commands: list, get, set, route, routes, sources, status, cpu, help\n");
    Remote_PrintStatus();
}

void App_Loop()
{
    uint32_t now = Timing_Millis();
    if (now != lastTick) {
        lastTick = now;
        ControlTick(now);
    }
    Relay_Update(now);
    Remote_Poll(now);
    Engine::PitchUpdate();  // The chain's pitch detector, if it has one (a few ms each hop, outside the interrupt)

    char line[64];
    if (Console_ReadLine(line, sizeof(line))) {
        Remote_HandleLine(line);
    }
}
