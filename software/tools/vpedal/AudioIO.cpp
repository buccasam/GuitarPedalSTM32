// platform/AudioIO.h on the PC, and the part of the audio both backends share.
#include <algorithm>

#include "Audio.h"
#include "Hardware.h"
#include "LivePitch.h"
#include "platform/AudioIO.h"

namespace {

AudioCallback callback = nullptr;

}  // namespace

bool AudioIO_Start(AudioCallback cb)
{
    callback = cb;
    return true;
}

void AudioIO_Lock() { engineLock.lock(); }
void AudioIO_Unlock() { engineLock.unlock(); }

void Audio_Run(const float *in, int inChannels, int channel, float *out, int outChannels, size_t frames)
{
    const float volume = hw.volume;
    const bool  through = hw.bypass || !hw.relay;  // Before/after, or the relay in bypass (as on the board)
    std::lock_guard<std::recursive_mutex> g(engineLock);
    for (size_t at = 0; at < frames; at += kBlockFrames) {
        size_t n = std::min(kBlockFrames, frames - at);
        float  dry[kBlockFrames], wet[kBlockFrames];
        for (size_t i = 0; i < n; i++) {
            dry[i] = in ? in[(at + i) * (size_t) inChannels + (size_t) channel] : 0.0f;
        }
        LivePitch_Feed(dry, n);  // The Pitch tab's live detector, when it's on
        if (callback) {
            callback(dry, wet, n);  // The pedal always runs, so its LFOs, envelopes and meters keep going
        } else {
            std::copy(dry, dry + n, wet);
        }
        const float *src = through ? dry : wet;
        if (!out) continue;
        for (size_t i = 0; i < n; i++) {
            float s = std::clamp(src[i] * volume, -1.0f, 1.0f);
            for (int c = 0; c < outChannels; c++) out[(at + i) * (size_t) outChannels + (size_t) c] = s;
        }
    }
}
