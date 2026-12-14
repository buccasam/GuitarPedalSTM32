// A sound card through miniaudio (software/deps/miniaudio): the guitar in on one input channel, the pedal's
// output on every output channel. WASAPI on Windows (exclusive mode for low latency, falling back to shared
// when the card is busy; --shared forces shared), PulseAudio or ALSA on Linux, Core Audio on macOS.
//
// Two devices, not miniaudio's duplex one: a capture device whose callback only queues the guitar into a ring
// buffer, and a playback device whose callback runs the pedal on what is queued. Each has its own thread
// driven by its own device events, so neither waits for the other. (miniaudio's WASAPI duplex reads and
// writes in turn on one thread, and when the capture side falls behind it throws half its buffer away: you
// hear the sound cut out.)
//
// The ring holds as little as it can: the playback side keeps a margin of a few frames in it, grows the margin
// when it runs dry (an underrun: a short silence) and drops whatever builds up beyond it (a drop: a tiny
// skip), so the latency can't creep up. "@audio" lines report the latency and those counts.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cmath>
#include <cstdlib>
#include <vector>

#include "Audio.h"
#include "AudioAsio.h"
#include "Hardware.h"
#include "miniaudio.h"
#include "platform/AudioIO.h"

extern "C" float vpedal_stream_latency_ms(ma_device *device);  // miniaudio.c
extern "C" int vpedal_padding(ma_device *device);

namespace {

ma_context context;
bool       contextReady = false;
ma_device  capture, playback;
bool       captureReady = false, playbackReady = false;
int        inputChannel = 0;
bool       exclusiveMode = false;

// ---- The ring: one writer (capture thread), one reader (playback thread), mono ----
constexpr size_t   kRingSize = 1 << 14;  // Frames; a power of two
float              ring[kRingSize];
std::atomic<size_t> ringWrite{0}, ringRead{0};

// Playback side's state (its thread only)
constexpr size_t kStartMargin = 32;  // Frames: 0.7 ms against the two devices' callbacks jittering
size_t margin = kStartMargin;         // Frames kept in the ring beyond what a callback takes
bool   priming = true;      // Waiting for the ring to fill up to the margin
size_t minSpare = SIZE_MAX;  // Least spare (frames left after a callback) since the last check
size_t sinceCheck = 0;       // Frames played since the last check

// Stats, read by the main loop
std::atomic<uint32_t> underruns{0}, drops{0}, overflows{0};
std::atomic<uint64_t> captured{0}, played{0}, dropped{0};  // Frames, for the debug line
std::atomic<uint32_t> marginNow{0};
std::atomic<uint32_t> spareAverage{0};     // Frames, averaged over the last check
std::atomic<uint32_t> callbackPeakUs{0};   // Longest playback callback since the stats were last read
size_t spareTotal = 0, spareCount = 0;

// ---- --measure-latency: a click out once a second, timed when it comes back in through a cable ----
bool measuring = false;
using Clock = std::chrono::steady_clock;
std::atomic<int64_t>  clickAt{0};        // When the last click left the playback callback (ns, steady clock); 0 = none waiting
std::atomic<float>    measuredMs{-1.0f}; // Out to in, the last click; -1 none yet
std::atomic<uint32_t> measuredCount{0}, missed{0};

int64_t Ns(Clock::time_point t) { return std::chrono::duration_cast<std::chrono::nanoseconds>(t.time_since_epoch()).count(); }

bool Context()
{
    if (!contextReady) contextReady = ma_context_init(nullptr, 0, nullptr, &context) == MA_SUCCESS;
    if (!contextReady) fprintf(stderr, "vpedal: no audio system\n");
    return contextReady;
}

void OnCapture(ma_device *d, void *, const void *in, ma_uint32 frames)
{
    const float *src = (const float *) in;
    const int channels = (int) d->capture.channels;
    if (measuring) {
        // The click's arrival: the first loud sample since it went out. Its time: this buffer's last sample is
        // now, so sample i arrived (frames - 1 - i) samples ago
        const int64_t now = Ns(Clock::now()), sent = clickAt.load();
        for (ma_uint32 i = 0; sent && i < frames; i++) {
            if (std::fabs(src[(size_t) i * channels + inputChannel]) < 0.02f) continue;
            int64_t at = now - (int64_t) ((frames - 1 - i) * 1e9 / kSampleRate);
            measuredMs = (float) ((at - sent) / 1e6);
            measuredCount++;
            clickAt = 0;
            break;
        }
        if (sent && now - sent > 500000000) {  // Half a second and nothing: not looped back, or too quiet
            missed++;
            clickAt = 0;
        }
    }
    const float gain = hw.inputGain;
    size_t w = ringWrite.load(std::memory_order_relaxed), r = ringRead.load(std::memory_order_acquire);
    size_t room = kRingSize - (w - r);
    if (frames > room) {
        overflows++;  // The playback side has stopped taking: lose the newest
        frames = (ma_uint32) room;
    }
    for (ma_uint32 i = 0; i < frames; i++) ring[(w + i) & (kRingSize - 1)] = src[(size_t) i * channels + inputChannel] * gain;
    ringWrite.store(w + frames, std::memory_order_release);
    captured += frames;
}

void OnPlayback(ma_device *d, void *out, const void *, ma_uint32 frames)
{
    const auto start = std::chrono::steady_clock::now();
    static std::vector<float> in;
    if (in.size() < frames) in.resize(frames);  // Only grows on the first callbacks

    size_t r = ringRead.load(std::memory_order_relaxed), w = ringWrite.load(std::memory_order_acquire);
    size_t have = w - r;
    bool silent = false;
    if (priming) {
        if (have >= frames + margin) priming = false;
        else silent = true;
    } else if (have < frames) {
        if (played >= (uint64_t) kSampleRate) underruns++;  // Ran dry (not counted while it settles, the first second): keep a bigger margin from now on, and wait for it
        margin = std::min<size_t>(margin + 16, 2048);
        priming = true;
        silent = true;
    }
    if (silent) {
        std::fill(in.begin(), in.begin() + frames, 0.0f);  // The pedal keeps running (its LFOs, tempo) on silence
    } else {
        for (ma_uint32 i = 0; i < frames; i++) in[i] = ring[(r + i) & (kRingSize - 1)];
        r += frames;
        size_t spare = have - frames;
        minSpare = std::min(minSpare, spare);
        spareTotal += spare;
        spareCount++;
    }

    // Twice a second: whatever was always in the ring beyond the margin is only delay, so drop it
    sinceCheck += frames;
    if (sinceCheck >= (size_t) kSampleRate / 2) {
        if (minSpare != SIZE_MAX && minSpare > margin + 8) {
            r += minSpare - margin;
            dropped += minSpare - margin;
            if (played >= (uint64_t) kSampleRate) drops++;
        }
        spareAverage = spareCount ? (uint32_t) (spareTotal / spareCount) : 0;
        spareTotal = spareCount = 0;
        minSpare = SIZE_MAX;
        sinceCheck = 0;
    }
    ringRead.store(r, std::memory_order_release);
    marginNow = (uint32_t) margin;

    if (measuring) {
        // Only the clicks: a 1 ms burst at 2 kHz, half scale, at the start of each second of output
        float *o = (float *) out;
        const int ch = (int) d->playback.channels;
        for (ma_uint32 i = 0; i < frames; i++) {
            uint64_t n = (played + i) % (uint64_t) kSampleRate;
            float v = 0.0f;
            if (n < 48 && played + i >= (uint64_t) kSampleRate) {
                if (n == 0) clickAt = Ns(start) + (int64_t) (i * 1e9 / kSampleRate);
                v = 0.5f * sinf(6.2831853f * 2000.0f * n / kSampleRate) * sinf(3.14159265f * n / 48.0f);
            }
            for (int c = 0; c < ch; c++) o[(size_t) i * ch + c] = v;
        }
        played += frames;
        return;
    }
    played += frames;
    Audio_Run(in.data(), 1, 0, (float *) out, (int) d->playback.channels, frames);

    uint32_t us = (uint32_t) std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - start).count();
    if (us > callbackPeakUs) callbackPeakUs = us;
}

bool FindDevices(ma_device_info **playbackInfo, ma_uint32 *playbackCount, ma_device_info **captureInfo, ma_uint32 *captureCount)
{
    if (!Context()) return false;
    if (ma_context_get_devices(&context, playbackInfo, playbackCount, captureInfo, captureCount) != MA_SUCCESS) {
        fprintf(stderr, "vpedal: can't list the sound cards\n");
        return false;
    }
    return true;
}

ma_device_config Config(ma_device_type type, const AudioOptions &o, bool exclusive)
{
    ma_device_config config = ma_device_config_init(type);
    config.sampleRate = (ma_uint32) kSampleRate;  // The pedal's rate; miniaudio converts if the card runs another
    config.periodSizeInFrames = (ma_uint32) o.period;
    config.performanceProfile = ma_performance_profile_low_latency;
    config.noPreSilencedOutputBuffer = MA_TRUE;
    config.noClip = MA_TRUE;
    // WASAPI: the "Pro Audio" thread class, and no Windows resampling (its low-latency shared mode needs the card
    // at 48 kHz, its default format in Sound settings)
    config.wasapi.usage = ma_wasapi_usage_pro_audio;
    config.wasapi.noAutoConvertSRC = MA_TRUE;
    config.wasapi.noDefaultQualitySRC = MA_TRUE;
    if (type == ma_device_type_capture) {
        config.capture.format = ma_format_f32;
        config.capture.channels = 0;  // The card's own channel count, so any input can be picked
        if (exclusive) config.capture.shareMode = ma_share_mode_exclusive;
        config.dataCallback = OnCapture;
    } else {
        config.playback.format = ma_format_f32;
        config.playback.channels = 2;
        if (exclusive) config.playback.shareMode = ma_share_mode_exclusive;
        config.dataCallback = OnPlayback;
    }
    return config;
}

void CloseDevices()
{
    if (playbackReady) ma_device_uninit(&playback);
    if (captureReady) ma_device_uninit(&capture);
    playbackReady = captureReady = false;
}

bool Open(const AudioOptions &o, bool exclusive)
{
    ma_device_info *playbackInfo, *captureInfo;
    ma_uint32 playbackCount, captureCount;
    if (!FindDevices(&playbackInfo, &playbackCount, &captureInfo, &captureCount)) return false;
    if (o.input >= (int) captureCount || o.output >= (int) playbackCount) {
        fprintf(stderr, "vpedal: no such sound card (see --list-devices)\n");
        return false;
    }

    ma_device_config cc = Config(ma_device_type_capture, o, exclusive);
    cc.capture.pDeviceID = o.input >= 0 ? &captureInfo[o.input].id : nullptr;
    ma_device_config pc = Config(ma_device_type_playback, o, exclusive);
    pc.playback.pDeviceID = o.output >= 0 ? &playbackInfo[o.output].id : nullptr;
    captureReady = ma_device_init(&context, &cc, &capture) == MA_SUCCESS;
    playbackReady = captureReady && ma_device_init(&context, &pc, &playback) == MA_SUCCESS;
    if (!playbackReady) {
        CloseDevices();
        return false;
    }
    if (o.channel >= (int) capture.capture.channels) {
        fprintf(stderr, "vpedal: '%s' has %u input channels, not %d\n", capture.capture.name, capture.capture.channels,
                o.channel + 1);
        CloseDevices();
        return false;
    }
    inputChannel = o.channel;
    exclusiveMode = exclusive;
    measuring = o.measure;
    ringWrite = ringRead = 0;
    priming = true;
    margin = kStartMargin;
    if (ma_device_start(&playback) != MA_SUCCESS || ma_device_start(&capture) != MA_SUCCESS) {
        fprintf(stderr, "vpedal: can't start the sound card\n");
        CloseDevices();
        return false;
    }
    printf("audio %s%s in '%s' channel %d of %u (%u Hz, %u x %u frames), out '%s' (%u Hz, %u x %u frames)\n",
           ma_get_backend_name(context.backend), exclusive ? " exclusive" : " shared", capture.capture.name, o.channel + 1,
           capture.capture.channels, capture.capture.internalSampleRate, capture.capture.internalPeriods,
           capture.capture.internalPeriodSizeInFrames, playback.playback.name, playback.playback.internalSampleRate,
           playback.playback.internalPeriods, playback.playback.internalPeriodSizeInFrames);
    float inMs = vpedal_stream_latency_ms(&capture), outMs = vpedal_stream_latency_ms(&playback);
    if (inMs >= 0 && outMs >= 0) fprintf(stderr, "vpedal: the drivers report %.1f ms in, %.1f ms out\n", inMs, outMs);
    return true;
}

}  // namespace

bool Audio_ListDevices()
{
    ma_device_info *playbackInfo, *captureInfo;
    ma_uint32 playbackCount, captureCount;
    if (!FindDevices(&playbackInfo, &playbackCount, &captureInfo, &captureCount)) return false;
    printf("backend %s\n", ma_get_backend_name(context.backend));
#ifdef _WIN32
    Asio_List();
#endif
    for (ma_uint32 i = 0; i < captureCount; i++) printf("in %u%s %s\n", i, captureInfo[i].isDefault ? "*" : "", captureInfo[i].name);
    for (ma_uint32 i = 0; i < playbackCount; i++) printf("out %u%s %s\n", i, playbackInfo[i].isDefault ? "*" : "", playbackInfo[i].name);
    return true;
}

bool Audio_Open(const AudioOptions &o)
{
#ifdef _WIN32
    if (o.asio >= 0) return Asio_Open(o);
#endif
    // Exclusive mode only means something to WASAPI; elsewhere miniaudio opens the devices as usual. No quiet
    // fallback to shared mode: ~50 ms instead of ~7 isn't playable, so say why instead.
    if (Open(o, !o.shared)) return true;
    if (!o.shared && context.backend == ma_backend_wasapi) {
        fprintf(stderr, "vpedal: the interface is in use, so exclusive mode (low latency) is refused. Close what is "
                        "using it (a browser tab or player, a DAW), or use shared mode (~50 ms latency)\n");
    } else {
        fprintf(stderr, "vpedal: can't open the sound card\n");
    }
    return false;
}

void Audio_Close()
{
#ifdef _WIN32
    Asio_Close();
#endif
    CloseDevices();
}

bool Audio_Measured(float *ms, uint32_t *count, uint32_t *missedCount)
{
#ifdef _WIN32
    if (Asio_Running()) return Asio_Measured(ms, count, missedCount);
#endif
    *ms = measuredMs;
    *count = measuredCount;
    *missedCount = missed;
    return measuring;
}

bool Audio_Stats(AudioStats *s)
{
#ifdef _WIN32
    if (Asio_Running()) return Asio_Stats(s);
#endif
    if (!playbackReady) return false;
    // Latency of the path through the PC: a capture period to arrive, what waits in the ring, the playback
    // buffer. The drivers and converters add their own on top, which only a loopback cable can measure.
    double frames = capture.capture.internalPeriodSizeInFrames + spareAverage.load() +
                    (double) playback.playback.internalPeriodSizeInFrames * playback.playback.internalPeriods;
    s->latencyMs = (float) (1000.0 * frames / kSampleRate);
    s->ringMs = (float) (1000.0 * spareAverage.load() / kSampleRate);
    s->underruns = underruns;
    s->drops = drops;
    s->overflows = overflows;
    double periodUs = 1e6 * playback.playback.internalPeriodSizeInFrames / kSampleRate;
    s->loadPeak = (float) (100.0 * callbackPeakUs.exchange(0) / periodUs);
    s->exclusive = exclusiveMode;
    if (getenv("VPEDAL_DEBUG")) fprintf(stderr, "debug padding in %d out %d, capture buffer %u, playback buffer %u\n", vpedal_padding(&capture), vpedal_padding(&playback), capture.wasapi.actualBufferSizeInFramesCapture, playback.wasapi.actualBufferSizeInFramesPlayback);
    if (getenv("VPEDAL_DEBUG")) fprintf(stderr, "debug captured %llu played %llu dropped %llu margin %u spare %u\n", (unsigned long long) captured.load(), (unsigned long long) played.load(), (unsigned long long) dropped.load(), marginNow.load(), spareAverage.load());
    return true;
}
