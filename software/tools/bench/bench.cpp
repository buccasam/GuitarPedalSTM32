// PC bench: the engine and one chain, with no hardware, running "bench fx" (app/Bench.h) and printing what it
// says. Commands on the command line run first (e.g. "set clip.on 1"). Times are the PC's: Timing_CpuHz is
// 1 GHz, so "cycles" are nanoseconds and the shares are of this PC. bench.py turns them into estimates for the
// pedal.
#include <chrono>
#include <cstdarg>
#include <cstdio>

#include "app/Bench.h"
#include "app/Commands.h"
#include "app/Engine.h"
#include "platform/AudioIO.h"
#include "platform/Console.h"
#include "platform/Timing.h"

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
    Engine::Init(kSampleRate, 120.0f);
    for (int i = 1; i < argc; i++) {
        if (!Commands_Run(argv[i], [](const char *s) { Print(s); })) fprintf(stderr, "bad command: %s\n", argv[i]);
    }
    Bench_Command("bench fx");
    return 0;
}
