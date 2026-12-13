#include "LivePitch.h"

#include <atomic>
#include <chrono>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "Hardware.h"
#include "lib/pitch/PitchDetector.h"
#include "platform/Console.h"

namespace {

constexpr float  kRate = 48000.0f;
constexpr size_t kRing = 1 << 16;  // About 1.4 s at 48 kHz: plenty, the thread takes it every few ms

float               ring[kRing];
std::atomic<size_t> written{0}, taken{0};  // Samples ever written by the audio, and taken by the thread
std::atomic<bool>   on{false};             // Detecting
std::atomic<bool>   recording{false};      // Recording asked for (the thread opens and closes the files)

std::mutex  requestLock;  // What the stdin thread asks of the worker
std::string settings;     // The words of the last "pitch on"
bool        restart = false;
std::string recName;      // "pitch rec <name>"; empty with recStop: stop
bool        recStart = false, recStop = false;
std::string recDir;

std::thread       worker;
std::atomic<bool> stopping{false};

PitchDetector detector;  // Big (its buffers): not on a stack
bool          detectorReady = false;
std::string   detectorWords;

// The recording, owned by the worker thread
FILE       *wav = nullptr, *log = nullptr;
std::string wavName;
uint32_t    recFrames = 0;

void Put32(unsigned char *p, uint32_t v) { for (int i = 0; i < 4; i++) p[i] = (unsigned char) (v >> (8 * i)); }
void Put16(unsigned char *p, uint16_t v) { p[0] = (unsigned char) v; p[1] = (unsigned char) (v >> 8); }

void WavHeader(FILE *f, uint32_t frames)
{
    unsigned char h[44];
    uint32_t data = frames * 3;
    memcpy(h, "RIFF", 4);
    Put32(h + 4, 36 + data);
    memcpy(h + 8, "WAVEfmt ", 8);
    Put32(h + 16, 16);
    Put16(h + 20, 1);  // PCM
    Put16(h + 22, 1);  // Mono
    Put32(h + 24, (uint32_t) kRate);
    Put32(h + 28, (uint32_t) kRate * 3);
    Put16(h + 32, 3);
    Put16(h + 34, 24);
    memcpy(h + 36, "data", 4);
    Put32(h + 40, data);
    fseek(f, 0, SEEK_SET);
    fwrite(h, 1, sizeof(h), f);
    fseek(f, 0, SEEK_END);
}

void InfoLine(char *buf, size_t size)
{
    snprintf(buf, size, "@pitchinfo %.1f %.5f %.5f %.5f %.0f\n", detector.Rate(), detector.WindowSeconds(),
             detector.HopSeconds(), detector.DelaySeconds(), detector.OpsPerSecond());
}

void StopRecording()
{
    if (!wav) return;
    WavHeader(wav, recFrames);
    fclose(wav);
    wav = nullptr;
    if (log) fclose(log);
    log = nullptr;
    Console_Printf("@pitchrec saved %s %.1f\n", wavName.c_str(), recFrames / kRate);
}

bool Exists(const std::string &path)
{
    FILE *f = fopen(path.c_str(), "rb");
    if (f) fclose(f);
    return f != nullptr;
}

void StartRecording(std::string name)
{
    StopRecording();
    // Never over an earlier recording: name-2, name-3...
    std::string stem = name;
    for (int n = 2; Exists(recDir + "/" + name + ".wav") && n < 1000; n++) name = stem + "-" + std::to_string(n);
    std::string base = recDir + "/" + name;
    wav = fopen((base + ".wav").c_str(), "wb");
    if (!wav) {
        Console_Printf("@pitchrec error can't write %s.wav\n", base.c_str());
        recording = false;
        return;
    }
    WavHeader(wav, 0);
    recFrames = 0;
    wavName = name + ".wav";
    log = fopen((base + ".pitch.txt").c_str(), "w");
    if (log) {
        fprintf(log, "# detector %s, settings:%s\n", on ? "on" : "off", detectorWords.c_str());
        if (on && detectorReady) {
            char info[128];
            InfoLine(info, sizeof(info));
            fputs(info, log);
        }
    }
    Console_Printf("@pitchrec started %s\n", wavName.c_str());
}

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

std::string FrameLine(double at, const PitchDetector::Frame &raw, const PitchDetector::Frame &held)
{
    char head[64];
    snprintf(head, sizeof(head), "@pitch %.3f %.1f %d", at < 0 ? 0.0 : at, held.levelDb, held.main);
    std::string line = head;
    AddNotes(line, raw);
    AddNotes(line, held);
    line += '\n';
    return line;
}

void ApplySettings(const std::string &words)
{
    PitchConfig cfg;
    const char *p = words.c_str();
    while (*p) {
        while (*p == ' ') p++;
        const char *end = p;
        while (*end && *end != ' ') end++;
        std::string word(p, end);
        p = end;
        if (word.empty()) continue;
        size_t eq = word.find('=');
        if (eq == std::string::npos || !cfg.Set(word.substr(0, eq).c_str(), word.substr(eq + 1).c_str())) {
            Console_Printf("@log pitch: bad setting '%s'\n", word.c_str());
        }
    }
    detector.Init(kRate, cfg);
    detectorReady = true;
    detectorWords = words;
    char info[128];
    InfoLine(info, sizeof(info));
    Console_Write(info);
    if (log) fputs(info, log);
}

void Run()
{
    double seconds = 0.0;  // Input analysed since the detector last (re)started
    std::vector<unsigned char> pcm;
    while (!stopping && !hw.quit) {
        bool fresh = false, start = false, stop = false;
        std::string words, name;
        {
            std::lock_guard<std::mutex> g(requestLock);
            fresh = restart;
            words = settings;
            restart = false;
            start = recStart;
            stop = recStop;
            name = recName;
            recStart = recStop = false;
        }
        if (fresh) {
            ApplySettings(words);
            if (!wav) taken = written.load();  // Start from now (unless recording: it mustn't skip)
            seconds = 0.0;
        }
        if (stop) StopRecording();
        if (start) StartRecording(name);

        size_t w = written.load(std::memory_order_acquire), t = taken.load();
        if (w - t > kRing) {  // Fell too far behind: skip ahead
            t = w - kRing / 2;
            if (wav) Console_Printf("@log pitch: the recording skipped some input (the PC was too busy)\n");
        }
        if ((!on && !wav) || w == t) {
            taken = w;
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
            continue;
        }
        pcm.clear();
        for (; t != w; t++) {
            float x = ring[t % kRing];
            if (wav) {
                long v = lroundf(std::fmax(-1.0f, std::fmin(1.0f, x)) * 8388607.0f);
                pcm.push_back((unsigned char) v);
                pcm.push_back((unsigned char) (v >> 8));
                pcm.push_back((unsigned char) (v >> 16));
                recFrames++;
            }
            if (!on || !detectorReady) continue;
            seconds += 1.0 / kRate;
            if (!detector.Push(x)) continue;
            const PitchDetector::Frame &raw = detector.Raw(), &held = detector.Held();
            Console_Write(FrameLine(seconds - detector.DelaySeconds(), raw, held).c_str());
            if (log) fputs(FrameLine(recFrames / kRate - detector.DelaySeconds(), raw, held).c_str(), log);
        }
        taken = t;
        if (wav && !pcm.empty()) fwrite(pcm.data(), 1, pcm.size(), wav);
    }
    StopRecording();
}

void StartWorker()
{
    if (!worker.joinable()) worker = std::thread(Run);
}

bool GoodName(const char *s)
{
    size_t n = strlen(s);
    if (n == 0 || n > 80 || s[0] == '.') return false;
    for (size_t i = 0; i < n; i++) {
        char c = s[i];
        if (!(isalnum((unsigned char) c) || c == '-' || c == '_' || c == '.')) return false;
    }
    return true;
}

}  // namespace

void LivePitch_SetRecordDir(const char *dir) { recDir = dir; }

bool LivePitch_Line(const char *line)
{
    if (strncmp(line, "pitch ", 6) != 0) return false;
    const char *rest = line + 6;
    if (strcmp(rest, "off") == 0) {
        on = false;
        return true;
    }
    if (strncmp(rest, "rec ", 4) == 0) {
        const char *name = rest + 4;
        std::lock_guard<std::mutex> g(requestLock);
        if (strcmp(name, "off") == 0) {
            recStop = true;
            recording = false;
        } else if (recDir.empty()) {
            Console_Printf("@pitchrec error no folder for recordings (--rec-dir)\n");
        } else if (!GoodName(name)) {
            Console_Printf("@pitchrec error bad name '%s': letters, digits, - _ . only\n", name);
        } else {
            recName = name;
            recStart = true;
            recording = true;
            StartWorker();
        }
        return true;
    }
    if (strncmp(rest, "on", 2) != 0 || (rest[2] != '\0' && rest[2] != ' ')) return false;
    {
        std::lock_guard<std::mutex> g(requestLock);
        settings = rest + 2;
        restart = true;
    }
    on = true;
    StartWorker();
    return true;
}

void LivePitch_Feed(const float *in, size_t n)
{
    if (!on && !recording) return;
    size_t w = written.load(std::memory_order_relaxed);
    for (size_t i = 0; i < n; i++) ring[(w + i) % kRing] = in[i];
    written.store(w + n, std::memory_order_release);
}

void LivePitch_Stop()
{
    stopping = true;
    if (worker.joinable()) worker.join();
}
