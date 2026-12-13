// The pedal's platform/ functions on the PC, except audio (Audio*.cpp): timing from the PC clock, the console
// on stdin/stdout, and the controls, LEDs and relay from Hardware (Hardware.h).
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <string>
#include <thread>

#include "Hardware.h"
#include "LivePitch.h"
#include "platform/Console.h"
#include "platform/Controls.h"
#include "platform/Footswitch.h"
#include "platform/Leds.h"
#include "platform/Relay.h"
#include "platform/Timing.h"
#include "platform/Toggle.h"

Hardware             hw;
std::recursive_mutex engineLock;

// ---- Timing ----

namespace {

const auto     kStart = std::chrono::steady_clock::now();
constexpr long kCpuHz = 280000000;  // The pedal's clock, so the cycle counts mean the same as on the board

long long Nanos()
{
    return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - kStart).count();
}

}  // namespace

void     Timing_Init() {}
uint32_t Timing_Millis() { return (uint32_t) (Nanos() / 1000000); }
uint32_t Timing_Cycles() { return (uint32_t) ((unsigned long long) Nanos() * (kCpuHz / 1000000) / 1000); }
uint32_t Timing_CpuHz() { return (uint32_t) kCpuHz; }

// ---- Controls, switches, LEDs, relay ----

void     Controls_Start() {}
uint16_t Controls_Raw(size_t i)
{
    float v = hw.controls[i].load();
    return (uint16_t) lroundf(std::fmin(1.0f, std::fmax(0.0f, v)) * 65535.0f);
}

bool Footswitch::ReadPressed() const
{
    return hw.footswitch[id_ == FootswitchId::Fs1 ? 0 : 1].load();
}

uint8_t Toggle::Read() const
{
    return (uint8_t) hw.toggle[id_ == ToggleId::Tog1 ? 0 : 1].load();
}

void Leds_Set(Led led, bool on) { hw.led[led == Led::Led1 ? 0 : 1] = on; }

void Relay_Init() { hw.relay = false; }
void Relay_Set(bool on, uint32_t) { hw.relay = on; }
void Relay_Update(uint32_t) {}

// ---- "hw" lines from the web app ----

bool Hardware_Line(const char *line)
{
    char what[16];
    float v;
    if (sscanf(line, "hw %15s %f", what, &v) != 2) return false;
    if (strncmp(what, "knob", 4) == 0 && what[4] >= '1' && what[4] <= '6' && what[5] == '\0') {
        hw.controls[what[4] - '1'] = v;
    } else if (strcmp(what, "exp") == 0) {
        hw.controls[6] = v;
    } else if (strcmp(what, "fs1") == 0 || strcmp(what, "fs2") == 0) {
        hw.footswitch[what[2] - '1'] = v >= 0.5f;
    } else if (strcmp(what, "tog1") == 0 || strcmp(what, "tog2") == 0) {
        hw.toggle[what[3] - '1'] = (int) std::fmin(2.0f, std::fmax(0.0f, roundf(v)));
    } else if (strcmp(what, "gain") == 0) {
        hw.inputGain = powf(10.0f, v / 20.0f);
    } else if (strcmp(what, "volume") == 0) {
        hw.volume = std::fmin(2.0f, std::fmax(0.0f, v));
    } else if (strcmp(what, "bypass") == 0) {
        hw.bypass = v >= 0.5f;
    } else {
        return false;
    }
    return true;
}

// ---- Console: stdin and stdout ----

namespace {

std::mutex              consoleLock;
std::deque<std::string> lines;   // Commands waiting for the main loop
std::string             output;  // What the pedal has printed, not yet written

void ReadStdin()
{
    char buf[256];
    while (fgets(buf, sizeof(buf), stdin)) {
        buf[strcspn(buf, "\r\n")] = '\0';
        if (strcmp(buf, "quit") == 0) break;
        if (strncmp(buf, "hw ", 3) == 0) {
            // Hardware moves straight away, from this thread: no reply, as a real knob has none
            if (!Hardware_Line(buf)) fprintf(stderr, "vpedal: bad hardware line '%s'\n", buf);
            continue;
        }
        if (LivePitch_Line(buf)) continue;  // "pitch on ..." / "pitch off": the Pitch tab, no reply
        std::lock_guard<std::mutex> g(consoleLock);
        lines.emplace_back(buf);
    }
    hw.quit = true;
}

}  // namespace

void Console_StartReader() { std::thread(ReadStdin).detach(); }

void Console_Init() {}

void Console_Write(const char *s)
{
    std::lock_guard<std::mutex> g(consoleLock);
    output += s;
}

void Console_Printf(const char *fmt, ...)
{
    char buf[512];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    Console_Write(buf);
}

bool Console_ReadLine(char *buf, size_t size)
{
    std::lock_guard<std::mutex> g(consoleLock);
    if (lines.empty()) return false;
    snprintf(buf, size, "%s", lines.front().c_str());
    lines.pop_front();
    return true;
}

void Console_Flush()
{
    std::string out;
    {
        std::lock_guard<std::mutex> g(consoleLock);
        out.swap(output);
    }
    if (out.empty()) return;
    fwrite(out.data(), 1, out.size(), stdout);
    fflush(stdout);
}
