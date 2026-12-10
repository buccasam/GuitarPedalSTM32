#include "app/App.h"

#include <cctype>
#include <cmath>
#include <cstdlib>
#include <strings.h>

#include "app/Flinch.h"
#include "lib/tempo/TapTempo.h"
#include "lib/tempo/TempoClock.h"
#include "platform/AudioIO.h"
#include "platform/Console.h"
#include "platform/Controls.h"
#include "platform/Footswitch.h"
#include "platform/Leds.h"
#include "platform/Relay.h"
#include "platform/Timing.h"

namespace {

constexpr float kDefaultBpm = 100.0f;  // Used until FS2 has been tapped twice

Footswitch fs1;  // Momentary: held = stutter
Footswitch fs2;  // Tap tempo
TapTempo   tapTempo;    // Measures FS2 taps
TempoClock tempoClock;  // The tempo everything plays at, set from tapTempo

// Audio interrupt: every 12 frames
void ProcessAudio(const float *in, float *out, size_t frames)
{
    tempoClock.Advance(frames);
    for (size_t i = 0; i < frames; i++) {
        out[i] = Flinch_Process(in[i]);
    }
}

// ---- Console output ----

void PrintDuty()
{
    // Gain in hundredths of a dB, without float printf: 20 * log10(gain)
    int32_t dbX100 = (int32_t) lroundf(2000.0f * log10f(Flinch_Gain()));
    uint32_t mag = (uint32_t) (dbX100 < 0 ? -dbX100 : dbX100);
    Console_Printf("Duty = %lu%% (gain %c%lu.%02lu dB)\n", (unsigned long) Flinch_Duty(), dbX100 < 0 ? '-' : '+',
                   (unsigned long) (mag / 100), (unsigned long) (mag % 100));
}

void PrintTapTempo()
{
    uint32_t bpmX100 = (uint32_t) lroundf(tempoClock.Bpm() * 100.0f);
    uint32_t sliceMs = (Flinch_SliceLen() + 24) / 48;
    Console_Printf("Tempo = %lu.%02lu BPM%s, semiquaver = %lu ms\n", (unsigned long) (bpmX100 / 100),
                   (unsigned long) (bpmX100 % 100), tapTempo.BpmX100() ? "" : " (default, tap FS2 twice)",
                   (unsigned long) sliceMs);
}

void PrintStatus()
{
    Console_Write("--- status ---\n");
    PrintTapTempo();
    PrintDuty();
    Console_Printf("FS1 %s (%s)\n", fs1.Down() ? "down" : "up", fs1.Down() ? "flinch" : "dry");
    Console_Write("--------------\n");
}

// ---- Commands ----

bool CommandIs(const char *line, const char *cmd)
{
    // Case-insensitive match, ignoring surrounding spaces
    while (*line == ' ') line++;
    while (*cmd) {
        if (tolower((unsigned char) *line++) != *cmd++) return false;
    }
    while (*line == ' ') line++;
    return *line == '\0';
}

// Parses "duty N" or a bare "N". Returns false if the line isn't a duty command.
bool ParseDuty(const char *line, long *duty)
{
    while (*line == ' ') line++;
    if (strncasecmp(line, "duty", 4) == 0) {
        line += 4;
    }
    char *end;
    *duty = strtol(line, &end, 10);
    if (end == line) return false;
    while (*end == ' ') end++;
    return *end == '\0';
}

void HandleCommand(const char *line)
{
    long duty;
    if (CommandIs(line, "status")) {
        PrintStatus();
    } else if (ParseDuty(line, &duty)) {
        if (duty < (long) kFlinchDutyMin || duty > (long) kFlinchDutyMax) {
            Console_Printf("Duty must be %lu-%lu\n", (unsigned long) kFlinchDutyMin, (unsigned long) kFlinchDutyMax);
        } else {
            Flinch_SetDuty((uint32_t) duty);
            PrintDuty();
        }
    } else {
        Console_Printf("Unknown command '%s'. Try: duty 10-200, status\n", line);
    }
}

}  // namespace

void App_Init()
{
    Controls_Start();
    Relay_Init();  // Off until the codec is running; switched on below and left on
    tempoClock.Init(kSampleRate, kDefaultBpm);  // Before audio starts: ProcessAudio advances it
    AudioIO_Start(ProcessAudio);

    Console_Init();
    Timing_Init();
    tapTempo.Init(Timing_CpuHz());
    Flinch_SetBpm(tempoClock.Bpm());
    Flinch_SetDuty(kFlinchDutyDefault);
    Relay_Set(true, Timing_Millis());  // Audio always goes through the codec; FS1 up passes it straight through

    Console_Write("\n\n=== GuitarPedalSTM32 flinch (fx/flinch) ===\n"
                  "Tap FS2 for tempo, hold FS1 to stutter. Send 'duty 10'..'duty 200' (or just the number), or 'status'.\n");

    fs1.Init(FootswitchId::Fs1);
    fs2.Init(FootswitchId::Fs2);
    PrintStatus();
}

void App_Loop()
{
    uint32_t now = Timing_Millis();

    if (fs1.Update(now)) {
        Flinch_SetHeld(fs1.Down());
        Leds_Set(Led::Led1, fs1.Down());
        Console_Write(fs1.Down() ? "FS1 down: flinch\n" : "FS1 up: dry\n");
    }
    Relay_Update(now);
    if (fs2.Update(now) && fs2.Down()) {
        tempoClock.ResetPhase();  // Each tap is on the beat
        if (tapTempo.Tap(now, fs2.EdgeCycles())) {
            tempoClock.SetBpm(tapTempo.Bpm());
            Flinch_SetBpm(tempoClock.Bpm());  // Takes effect on the next FS1 press
            PrintTapTempo();
        }
    }

    char line[32];
    if (Console_ReadLine(line, sizeof(line))) {
        HandleCommand(line);
    }
}
