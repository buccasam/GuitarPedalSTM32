#include "app/Bench.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <new>
#include <strings.h>

#include "lib/pitch/PitchDetector.h"
#include "platform/AudioIO.h"
#include "platform/Console.h"
#include "platform/Timing.h"

namespace {

constexpr size_t kSignal = 4800;  // 0.1 s, played 10 times
float signal[kSignal];
// The detector is big (its buffers) and has non-zero defaults, so a plain static one would be copied whole from
// flash at start-up (and doesn't fit there). Built at run time in zeroed RAM (.bss) instead
alignas(PitchDetector) unsigned char detectorRam[sizeof(PitchDetector)];
PitchDetector *detector = nullptr;

void MakeChord()
{
    static const float kHz[] = {130.81f, 164.81f, 196.0f};  // C3 E3 G3
    for (size_t i = 0; i < kSignal; i++) {
        float s = 0.0f;
        for (float f : kHz) {
            for (int h = 1; h <= 8; h++) s += sinf(6.2831853f * f * (float) h * (float) i / kSampleRate) / (float) h;
        }
        signal[i] = 0.1f * s;
    }
}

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
    uint32_t permille = (uint32_t) (total * 1000ull / hz);
    uint32_t worstUs = (uint32_t) ((uint64_t) worst * 1000000ull / hz);
    const PitchDetector::Frame &held = detector->Held();
    Console_Printf("bench pitch: %lu.%lu%% of the CPU (%lu cycles per second of audio, clock %lu MHz)\n",
                   (unsigned long) (permille / 10), (unsigned long) (permille % 10), (unsigned long) total,
                   (unsigned long) (hz / 1000000));
    Console_Printf("  slowest frame %lu cycles (%lu us); %lu frames; holding %d notes, lowest midi %d\n",
                   (unsigned long) worst, (unsigned long) worstUs, (unsigned long) frames, held.count,
                   held.count ? (int) lroundf(held.notes[0].midi) : -1);
    Console_Printf("ok\n");
}

}  // namespace

bool Bench_Command(const char *line)
{
    if (strncasecmp(line, "bench", 5) != 0 || (line[5] != '\0' && line[5] != ' ')) return false;
    const char *rest = line + 5;
    while (*rest == ' ') rest++;
    if (strncasecmp(rest, "pitch", 5) == 0 && (rest[5] == '\0' || rest[5] == ' ')) {
        BenchPitch(rest + 5);
    } else {
        Console_Printf("err usage: bench pitch [name=value ...]\n");
    }
    return true;
}
