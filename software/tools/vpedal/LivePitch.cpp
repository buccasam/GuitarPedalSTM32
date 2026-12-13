#include "LivePitch.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>

#include "Hardware.h"
#include "lib/pitch/PitchDetector.h"
#include "platform/Console.h"

namespace {

constexpr float  kRate = 48000.0f;
constexpr size_t kRing = 1 << 16;  // About 1.4 s at 48 kHz: plenty, the thread takes it every few ms

float               ring[kRing];
std::atomic<size_t> written{0}, taken{0};  // Samples ever written by the audio, and taken by the thread
std::atomic<bool>   on{false};

std::mutex   settingsLock;
std::string  settings;           // The words of the last "pitch on"
bool         restart = false;    // A new "pitch on" since the thread last looked
std::thread  worker;
std::atomic<bool> stopping{false};

PitchDetector detector;  // Big (its buffers): not on a stack

void AddNotes(std::string &line, const PitchDetector::Frame &f)
{
    char buf[40];
    snprintf(buf, sizeof(buf), " %d", f.count);
    line += buf;
    for (int i = 0; i < f.count; i++) {
        snprintf(buf, sizeof(buf), " %.2f %.3f", f.notes[i].midi, f.notes[i].strength);
        line += buf;
    }
}

void Run()
{
    double seconds = 0.0;  // Input analysed since the last (re)start
    while (!stopping && !hw.quit) {
        bool fresh = false;
        std::string words;
        {
            std::lock_guard<std::mutex> g(settingsLock);
            if (restart) {
                restart = false;
                fresh = true;
                words = settings;
            }
        }
        if (fresh) {
            PitchConfig cfg;
            const char *p = words.c_str();
            while (*p) {
                while (*p == ' ') p++;
                const char *end = p;
                while (*end && *end != ' ') end++;
                std::string word(p, end);
                p = end;
                size_t eq = word.find('=');
                if (word.empty()) continue;
                if (eq == std::string::npos || !cfg.Set(word.substr(0, eq).c_str(), word.substr(eq + 1).c_str())) {
                    Console_Printf("@log pitch: bad setting '%s'\n", word.c_str());
                }
            }
            detector.Init(kRate, cfg);
            taken = written.load();  // Start from now, not from what waited in the ring
            seconds = 0.0;
            Console_Printf("@pitchinfo %.1f %.5f %.5f %.5f %.0f\n", detector.Rate(), detector.WindowSeconds(),
                           detector.HopSeconds(), detector.DelaySeconds(), detector.OpsPerSecond());
        }
        size_t w = written.load(std::memory_order_acquire), t = taken.load();
        if (w - t > kRing) t = w - kRing / 2;  // Fell too far behind: skip ahead
        if (!on || w == t) {
            taken = w;
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
            continue;
        }
        for (; t != w; t++) {
            seconds += 1.0 / kRate;
            if (!detector.Push(ring[t % kRing])) continue;
            const PitchDetector::Frame &held = detector.Held();
            double at = seconds - detector.DelaySeconds();
            char head[64];
            snprintf(head, sizeof(head), "@pitch %.3f %.1f %d", at < 0 ? 0.0 : at, held.levelDb, held.main);
            std::string line = head;
            AddNotes(line, detector.Raw());
            AddNotes(line, held);
            line += '\n';
            Console_Write(line.c_str());
        }
        taken = t;
    }
}

}  // namespace

bool LivePitch_Line(const char *line)
{
    if (strncmp(line, "pitch ", 6) != 0) return false;
    const char *rest = line + 6;
    if (strncmp(rest, "off", 3) == 0) {
        on = false;
        return true;
    }
    if (strncmp(rest, "on", 2) != 0 || (rest[2] != '\0' && rest[2] != ' ')) return false;
    {
        std::lock_guard<std::mutex> g(settingsLock);
        settings = rest + 2;
        restart = true;
    }
    on = true;
    if (!worker.joinable()) worker = std::thread(Run);
    return true;
}

void LivePitch_Feed(const float *in, size_t n)
{
    if (!on) return;
    size_t w = written.load(std::memory_order_relaxed);
    for (size_t i = 0; i < n; i++) ring[(w + i) % kRing] = in[i];
    written.store(w + n, std::memory_order_release);
}

void LivePitch_Stop()
{
    stopping = true;
    if (worker.joinable()) worker.join();
}
