// miniaudio's implementation, with only the device I/O compiled in.
#define MA_NO_DECODING
#define MA_NO_ENCODING
#define MA_NO_GENERATION
#define MA_NO_RESOURCE_MANAGER
#define MA_NO_NODE_GRAPH
#define MA_NO_ENGINE
#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"

// The latency WASAPI says a device's stream has (its driver's own estimate, in ms), or -1 when not on WASAPI.
// For the virtual pedal's "audio" line: the part of the delay outside its own buffers.
float vpedal_stream_latency_ms(ma_device *device)
{
#if defined(MA_HAS_WASAPI)
    if (device->pContext->backend != ma_backend_wasapi) return -1.0f;
    ma_IAudioClient *client = (ma_IAudioClient *) (device->type == ma_device_type_capture ? device->wasapi.pAudioClientCapture
                                                                                          : device->wasapi.pAudioClientPlayback);
    MA_REFERENCE_TIME t = 0;
    if (client == NULL || FAILED(ma_IAudioClient_GetStreamLatency(client, &t))) return -1.0f;
    return (float) t / 10000.0f;  // 100 ns units
#else
    (void) device;
    return -1.0f;
#endif
}

// Frames waiting in a device's WASAPI buffer now (capture: not read yet; playback: not played yet), or -1
int vpedal_padding(ma_device *device)
{
#if defined(MA_HAS_WASAPI)
    if (device->pContext->backend != ma_backend_wasapi) return -1;
    ma_IAudioClient *client = (ma_IAudioClient *) (device->type == ma_device_type_capture ? device->wasapi.pAudioClientCapture
                                                                                          : device->wasapi.pAudioClientPlayback);
    ma_uint32 padding = 0;
    if (client == NULL || FAILED(ma_IAudioClient_GetCurrentPadding(client, &padding))) return -1;
    return (int) padding;
#else
    (void) device;
    return -1;
#endif
}
