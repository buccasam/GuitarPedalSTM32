// No sound card: the pedal runs in real time on silence and its output goes nowhere. Its LFOs, tempo,
// switches and console all work, which is enough to test everything but the sound. Used when
// software/deps/miniaudio isn't there.
#include <atomic>
#include <chrono>
#include <cstdio>
#include <thread>

#include "Audio.h"
#include "platform/AudioIO.h"

namespace {

std::atomic<bool> running{false};
std::thread       worker;

}  // namespace

bool Audio_ListDevices()
{
    printf("none: built without software/deps/miniaudio, so no sound card\n");
    return true;
}

bool Audio_Open(const AudioOptions &)
{
    running = true;
    worker = std::thread([] {
        const auto start = std::chrono::steady_clock::now();
        size_t done = 0;
        while (running) {
            double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
            size_t due = (size_t) (seconds * kSampleRate);
            while (done + kBlockFrames <= due) {
                Audio_Run(nullptr, 1, 0, nullptr, 0, kBlockFrames);
                done += kBlockFrames;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    });
    printf("audio none: no sound card (built without software/deps/miniaudio)\n");
    return true;
}

bool Audio_Stats(AudioStats *) { return false; }
bool Audio_Measured(float *, uint32_t *, uint32_t *) { return false; }

void Audio_Close()
{
    running = false;
    if (worker.joinable()) worker.join();
}
