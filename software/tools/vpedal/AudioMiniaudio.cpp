// A sound card through miniaudio (software/deps/miniaudio): one duplex device, the guitar in on one input
// channel, the pedal's output on every output channel. WASAPI on Windows (exclusive mode for low latency,
// falling back to shared when the card is busy; --shared forces shared), PulseAudio or ALSA on Linux,
// Core Audio on macOS.
#include <cstdio>
#include <vector>

#include "Audio.h"
#include "miniaudio.h"
#include "platform/AudioIO.h"

namespace {

ma_context context;
bool       contextReady = false;
ma_device  device;
bool       deviceReady = false;
int        inputChannel = 0;

bool Context()
{
    if (!contextReady) contextReady = ma_context_init(nullptr, 0, nullptr, &context) == MA_SUCCESS;
    if (!contextReady) fprintf(stderr, "vpedal: no audio system\n");
    return contextReady;
}

void OnAudio(ma_device *d, void *out, const void *in, ma_uint32 frames)
{
    Audio_Run((const float *) in, (int) d->capture.channels, inputChannel, (float *) out, (int) d->playback.channels,
              frames);
}

}  // namespace

bool Audio_ListDevices()
{
    if (!Context()) return false;
    ma_device_info *playback, *capture;
    ma_uint32 playbackCount, captureCount;
    if (ma_context_get_devices(&context, &playback, &playbackCount, &capture, &captureCount) != MA_SUCCESS) {
        fprintf(stderr, "vpedal: can't list the sound cards\n");
        return false;
    }
    printf("backend %s\n", ma_get_backend_name(context.backend));
    for (ma_uint32 i = 0; i < captureCount; i++) printf("in %u%s %s\n", i, capture[i].isDefault ? "*" : "", capture[i].name);
    for (ma_uint32 i = 0; i < playbackCount; i++) printf("out %u%s %s\n", i, playback[i].isDefault ? "*" : "", playback[i].name);
    return true;
}

bool Open(const AudioOptions &o, bool exclusive);

bool Audio_Open(const AudioOptions &o)
{
    // Exclusive mode only means something to WASAPI; elsewhere miniaudio opens the device as usual
    if (!o.shared && Open(o, true)) return true;
    if (!o.shared) fprintf(stderr, "vpedal: exclusive mode refused (another program using the card?): trying shared mode\n");
    return Open(o, false);
}

bool Open(const AudioOptions &o, bool exclusive)
{
    if (!Context()) return false;
    ma_device_info *playback, *capture;
    ma_uint32 playbackCount, captureCount;
    if (ma_context_get_devices(&context, &playback, &playbackCount, &capture, &captureCount) != MA_SUCCESS) return false;
    if (o.input >= (int) captureCount || o.output >= (int) playbackCount) {
        fprintf(stderr, "vpedal: no such sound card (see --list-devices)\n");
        return false;
    }

    ma_device_config config = ma_device_config_init(ma_device_type_duplex);
    config.sampleRate = (ma_uint32) kSampleRate;  // The pedal's rate; miniaudio converts if the card runs another
    config.capture.format = ma_format_f32;
    config.capture.channels = 0;  // The card's own channel count, so any input can be picked
    config.capture.pDeviceID = o.input >= 0 ? &capture[o.input].id : nullptr;
    config.playback.format = ma_format_f32;
    config.playback.channels = 2;
    config.playback.pDeviceID = o.output >= 0 ? &playback[o.output].id : nullptr;
    config.periodSizeInFrames = (ma_uint32) o.period;
    config.performanceProfile = ma_performance_profile_low_latency;
    if (exclusive) config.capture.shareMode = config.playback.shareMode = ma_share_mode_exclusive;
    // WASAPI's low-latency shared mode (Windows 10+, small buffers) is only used when Windows isn't resampling:
    // the card must run at 48 kHz (its default format in Sound settings)
    config.wasapi.noAutoConvertSRC = MA_TRUE;
    config.wasapi.noDefaultQualitySRC = MA_TRUE;
    config.dataCallback = OnAudio;

    if (ma_device_init(&context, &config, &device) != MA_SUCCESS) {
        if (!exclusive) fprintf(stderr, "vpedal: can't open the sound card\n");
        return false;
    }
    deviceReady = true;
    if (o.channel >= (int) device.capture.channels) {
        fprintf(stderr, "vpedal: '%s' has %u input channels, not %d\n", device.capture.name, device.capture.channels,
                o.channel + 1);
        Audio_Close();
        return false;
    }
    inputChannel = o.channel;
    if (ma_device_start(&device) != MA_SUCCESS) {
        fprintf(stderr, "vpedal: can't start the sound card\n");
        Audio_Close();
        return false;
    }
    // Buffers each way: roughly what the round trip adds, on top of the drivers' own
    double ms = 1000.0 * (device.capture.internalPeriodSizeInFrames * device.capture.internalPeriods +
                          device.playback.internalPeriodSizeInFrames * device.playback.internalPeriods) /
                (double) device.sampleRate;
    printf("audio %s%s in '%s' channel %d of %u, out '%s', %u Hz, buffers %u+%u frames (~%.0f ms round trip)\n",
           ma_get_backend_name(context.backend), exclusive ? " exclusive" : "", device.capture.name, o.channel + 1, device.capture.channels,
           device.playback.name, device.sampleRate, device.capture.internalPeriodSizeInFrames * device.capture.internalPeriods,
           device.playback.internalPeriodSizeInFrames * device.playback.internalPeriods, ms);
    return true;
}

void Audio_Close()
{
    if (deviceReady) ma_device_uninit(&device);
    deviceReady = false;
}
