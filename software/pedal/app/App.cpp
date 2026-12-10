#include "app/App.h"

#include "app/Chain.h"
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

namespace {

constexpr float kDefaultBpm = 100.0f;  // Used until FS2 has been tapped twice

Footswitch fs1;       // Momentary: drives the chain's kChainFs1Param
Footswitch fs2;       // Tap tempo
TapTempo   tapTempo;  // Measures FS2 taps; the engine's TempoClock plays at the result
int        fs1Param = -1;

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

    if (kChainFs1Param) {
        fs1Param = Engine::Params().Find(kChainFs1Param);
    }

    Console_Printf("\n\n=== GuitarPedalSTM32, chain '%s' ===\n", kChainName);
    Console_Write("Tap FS2 for tempo. Commands: list, get <id>, set <id> <value>, bpm <value>, status, help\n");

    fs1.Init(FootswitchId::Fs1);
    fs2.Init(FootswitchId::Fs2);
    Remote_PrintStatus();
}

void App_Loop()
{
    uint32_t now = Timing_Millis();

    if (fs1.Update(now)) {
        if (fs1Param >= 0) {
            Engine::Params().Set(fs1Param, fs1.Down() ? 1.0f : 0.0f);
        }
        Leds_Set(Led::Led1, fs1.Down());
        Console_Write(fs1.Down() ? "FS1 down\n" : "FS1 up\n");
    }
    Relay_Update(now);
    if (fs2.Update(now) && fs2.Down()) {
        Engine::Tempo().ResetPhase();  // Each tap is on the beat
        if (tapTempo.Tap(now, fs2.EdgeCycles())) {
            Engine::Tempo().SetBpm(tapTempo.Bpm());  // Effects pick it up on the next block
            Remote_PrintTempo();
        }
    }

    char line[64];
    if (Console_ReadLine(line, sizeof(line))) {
        Remote_HandleLine(line);
    }
}
