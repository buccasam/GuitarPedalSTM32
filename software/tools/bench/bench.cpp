// PC bench: the engine and one chain, with no hardware, running "bench fx" (app/Bench.h) and printing what it
// says. Commands on the command line run first (e.g. "set clip.on 1"). Times are the PC's: Timing_CpuHz is
// 1 GHz, so "cycles" are nanoseconds and the shares are of this PC. bench.py turns them into estimates for the
// pedal.
//
//   bench-all --list            prints every module's parameters instead (the chain editor's catalog)
//   bench-all --check [m3 ...]  checks every module's sound instead, or those modules' (check.cpp)
//   bench-all --play m3 in.f32 out.f32 [drive=0.5 ...]   plays a sound through one module (hwtest.py compares the
//                                                         pedal with it), at its defaults but for the settings given
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstring>

#include "app/Bench.h"
#include "app/Commands.h"
#include "app/Engine.h"
#include "platform/AudioIO.h"
#include "platform/Console.h"
#include "platform/Timing.h"

#include "check.h"

namespace {
const auto kStart = std::chrono::steady_clock::now();
long long Nanos()
{
    return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - kStart).count();
}
void Print(const char *s) { fputs(s, stdout); }
}  // namespace

void     Console_Write(const char *s) { Print(s); }
void     Console_Printf(const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    vprintf(fmt, args);
    va_end(args);
}
uint32_t Timing_Cycles() { return (uint32_t) Nanos(); }
uint32_t Timing_CpuHz() { return 1000000000u; }
uint32_t Timing_Millis() { return (uint32_t) (Nanos() / 1000000); }
void     AudioIO_Lock() {}
void     AudioIO_Unlock() {}

int main(int argc, char **argv)
{
    if (argc > 1 && strcmp(argv[1], "--check") == 0) return Check_Modules(argc - 2, argv + 2) ? 1 : 0;
    if (argc >= 5 && strcmp(argv[1], "--play") == 0) return Play_Module(argv[2], argv[3], argv[4], argc - 5, argv + 5);
    Engine::Init(kSampleRate, 120.0f);
    if (argc > 1 && strcmp(argv[1], "--list") == 0) {
        Commands_Run("list", [](const char *s) { Print(s); });
        return 0;
    }
    for (int i = 1; i < argc; i++) {
        if (!Commands_Run(argv[i], [](const char *s) { Print(s); })) fprintf(stderr, "bad command: %s\n", argv[i]);
    }
    Bench_Command("bench fx");
    return 0;
}
