// ASIO on Windows: the interface's own low-latency driver, for cards whose Windows (WDM/WASAPI) path is slow.
// A Focusrite Scarlett Solo 2nd Gen measured ~207 ms through a cable with WASAPI exclusive mode, and ASIO
// reports 5.5 ms for the same card: the WDM path in its driver buffers far more than ASIO's.
//
// The pedal runs in the driver's buffer-switch callback, on the driver's own buffer size (its control panel's
// setting), with nothing queued in between: input buffer -> pedal -> output buffer.
//
// The ASIO interface is declared here by hand from its published layout (64-bit Windows: one calling
// convention), so there's no SDK to fetch. Drivers are found in the registry (HKLM\SOFTWARE\ASIO), as every
// ASIO host finds them.
#ifdef _WIN32

#include <windows.h>
#include <objbase.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "Audio.h"
#include "AudioAsio.h"
#include "Hardware.h"
#include "platform/AudioIO.h"


// ---- The ASIO interface ----
// Outside the anonymous namespace on purpose: with internal linkage GCC knows no class in this file implements
// IASIO, so it turns every call on it into a pure-virtual-call abort. The driver implements it, in its DLL.

using ASIOBool = long;
using ASIOError = long;
using ASIOSampleRate = double;
struct ASIOSamples { unsigned long hi, lo; };
struct ASIOTimeStamp { unsigned long hi, lo; };
struct ASIOClockSource { long index; long associatedChannel; long associatedGroup; ASIOBool isCurrentSource; char name[32]; };
struct ASIOChannelInfo { long channel; ASIOBool isInput; ASIOBool isActive; long channelGroup; long type; char name[32]; };
struct ASIOBufferInfo { ASIOBool isInput; long channelNum; void *buffers[2]; };
struct ASIOTime;
struct ASIOCallbacks {
    void (*bufferSwitch)(long doubleBufferIndex, ASIOBool directProcess);
    void (*sampleRateDidChange)(ASIOSampleRate sRate);
    long (*asioMessage)(long selector, long value, void *message, double *opt);
    ASIOTime *(*bufferSwitchTimeInfo)(ASIOTime *params, long doubleBufferIndex, ASIOBool directProcess);
};

struct IASIO : public IUnknown {
    virtual ASIOBool  init(void *sysHandle) = 0;
    virtual void      getDriverName(char *name) = 0;
    virtual long      getDriverVersion() = 0;
    virtual void      getErrorMessage(char *string) = 0;
    virtual ASIOError start() = 0;
    virtual ASIOError stop() = 0;
    virtual ASIOError getChannels(long *numInputChannels, long *numOutputChannels) = 0;
    virtual ASIOError getLatencies(long *inputLatency, long *outputLatency) = 0;
    virtual ASIOError getBufferSize(long *minSize, long *maxSize, long *preferredSize, long *granularity) = 0;
    virtual ASIOError canSampleRate(ASIOSampleRate sampleRate) = 0;
    virtual ASIOError getSampleRate(ASIOSampleRate *sampleRate) = 0;
    virtual ASIOError setSampleRate(ASIOSampleRate sampleRate) = 0;
    virtual ASIOError getClockSources(ASIOClockSource *clocks, long *numSources) = 0;
    virtual ASIOError setClockSource(long reference) = 0;
    virtual ASIOError getSamplePosition(ASIOSamples *sPos, ASIOTimeStamp *tStamp) = 0;
    virtual ASIOError getChannelInfo(ASIOChannelInfo *info) = 0;
    virtual ASIOError createBuffers(ASIOBufferInfo *bufferInfos, long numChannels, long bufferSize, ASIOCallbacks *callbacks) = 0;
    virtual ASIOError disposeBuffers() = 0;
    virtual ASIOError controlPanel() = 0;
    virtual ASIOError future(long selector, void *opt) = 0;
    virtual ASIOError outputReady() = 0;
};

constexpr ASIOError ASE_OK = 0;
// Sample types
enum { kInt16LSB = 16, kInt24LSB = 17, kInt32LSB = 18, kFloat32LSB = 19, kFloat64LSB = 20, kInt32LSB16 = 24,
       kInt32LSB18 = 25, kInt32LSB20 = 26, kInt32LSB24 = 27 };
// asioMessage selectors
enum { kSelectorSupported = 1, kEngineVersion, kResetRequest, kBufferSizeChange, kResyncRequest, kLatenciesChanged,
       kSupportsTimeInfo, kSupportsTimeCode };

namespace {

struct Driver { std::string name; CLSID clsid; };

std::vector<Driver> Drivers()
{
    std::vector<Driver> out;
    HKEY root;
    if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, "SOFTWARE\\ASIO", 0, KEY_READ, &root) != ERROR_SUCCESS) return out;
    char name[256];
    for (DWORD i = 0;; i++) {
        DWORD len = sizeof(name);
        if (RegEnumKeyExA(root, i, name, &len, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) break;
        char clsid[64];
        DWORD size = sizeof(clsid);
        if (RegGetValueA(root, name, "CLSID", RRF_RT_REG_SZ, nullptr, clsid, &size) != ERROR_SUCCESS) continue;
        wchar_t wide[64];
        MultiByteToWideChar(CP_ACP, 0, clsid, -1, wide, 64);
        Driver d{name, {}};
        if (CLSIDFromString(wide, &d.clsid) == NOERROR) out.push_back(d);
    }
    RegCloseKey(root);
    return out;
}

// ---- The running driver ----

IASIO         *asio = nullptr;
bool           running = false;
long           bufferSize = 0;
long           inType = 0, outType[2] = {0, 0};
int            outCount = 0;  // Output channels used: 1 or 2
ASIOBufferInfo buffers[3];    // The input channel, then one or two outputs
long           inLatency = 0, outLatency = 0;
std::vector<float> inF, outF;
std::string    driverName;
bool           outputReadyWorks = false;

// --measure-latency: a click out once a second, counted back in: the frames between them, on the driver's
// own timeline, are the whole round trip
bool                  measuring = false;
uint64_t              frameAt = 0;       // Frames since start
uint64_t              clickFrame = 0;    // When the last click went out; 0 = none waiting
std::atomic<float>    measuredMs{-1.0f};
std::atomic<uint32_t> measuredCount{0}, missed{0};
std::atomic<uint32_t> callbackPeakUs{0};

float ToFloat(long type, const void *buf, long i)
{
    switch (type) {
    case kInt16LSB:   return ((const int16_t *) buf)[i] / 32768.0f;
    case kInt24LSB: {
        const uint8_t *b = (const uint8_t *) buf + 3 * i;
        int32_t v = (int32_t) ((uint32_t) b[0] << 8 | (uint32_t) b[1] << 16 | (uint32_t) b[2] << 24);
        return v / 2147483648.0f;
    }
    case kInt32LSB:   return ((const int32_t *) buf)[i] / 2147483648.0f;
    case kFloat32LSB: return ((const float *) buf)[i];
    case kFloat64LSB: return (float) ((const double *) buf)[i];
    case kInt32LSB16: return ((const int32_t *) buf)[i] / 32768.0f;
    case kInt32LSB18: return ((const int32_t *) buf)[i] / 131072.0f;
    case kInt32LSB20: return ((const int32_t *) buf)[i] / 524288.0f;
    case kInt32LSB24: return ((const int32_t *) buf)[i] / 8388608.0f;
    default:          return 0.0f;
    }
}

void FromFloat(long type, void *buf, long i, float v)
{
    v = std::clamp(v, -1.0f, 1.0f);
    switch (type) {
    case kInt16LSB:   ((int16_t *) buf)[i] = (int16_t) lrintf(v * 32767.0f); break;
    case kInt24LSB: {
        int32_t s = (int32_t) lrint(v * 8388607.0);
        uint8_t *b = (uint8_t *) buf + 3 * i;
        b[0] = (uint8_t) s; b[1] = (uint8_t) (s >> 8); b[2] = (uint8_t) (s >> 16);
        break;
    }
    case kInt32LSB:   ((int32_t *) buf)[i] = (int32_t) lrint(v * 2147483647.0); break;
    case kFloat32LSB: ((float *) buf)[i] = v; break;
    case kFloat64LSB: ((double *) buf)[i] = v; break;
    case kInt32LSB16: ((int32_t *) buf)[i] = (int32_t) lrintf(v * 32767.0f); break;
    case kInt32LSB18: ((int32_t *) buf)[i] = (int32_t) lrintf(v * 131071.0f); break;
    case kInt32LSB20: ((int32_t *) buf)[i] = (int32_t) lrintf(v * 524287.0f); break;
    case kInt32LSB24: ((int32_t *) buf)[i] = (int32_t) lrintf(v * 8388607.0f); break;
    default: break;
    }
}

bool TypeKnown(long t)
{
    return t == kInt16LSB || t == kInt24LSB || t == kInt32LSB || t == kFloat32LSB || t == kFloat64LSB ||
           (t >= kInt32LSB16 && t <= kInt32LSB24);
}

void OnBuffer(long index, ASIOBool)
{
    LARGE_INTEGER t0, t1, f;
    QueryPerformanceCounter(&t0);
    const long n = bufferSize;
    const float gain = hw.inputGain;
    for (long i = 0; i < n; i++) inF[i] = ToFloat(inType, buffers[0].buffers[index], i);

    if (measuring) {
        for (long i = 0; i < n; i++) {
            if (clickFrame && std::fabs(inF[i]) >= 0.02f) {
                measuredMs = (float) (1000.0 * (double) (frameAt + i - clickFrame) / kSampleRate);
                measuredCount++;
                clickFrame = 0;
            }
        }
        if (clickFrame && frameAt - clickFrame > (uint64_t) kSampleRate / 2) {
            missed++;
            clickFrame = 0;
        }
        for (long i = 0; i < n; i++) {
            uint64_t at = frameAt + i, k = at % (uint64_t) kSampleRate;
            float v = 0.0f;
            if (k < 48 && at >= (uint64_t) kSampleRate) {
                if (k == 0) clickFrame = at;
                v = 0.5f * sinf(6.2831853f * 2000.0f * k / kSampleRate) * sinf(3.14159265f * k / 48.0f);
            }
            outF[i] = v;
        }
    } else {
        for (long i = 0; i < n; i++) inF[i] *= gain;
        Audio_Run(inF.data(), 1, 0, outF.data(), 1, (size_t) n);
    }
    for (int c = 0; c < outCount; c++) {
        for (long i = 0; i < n; i++) FromFloat(outType[c], buffers[1 + c].buffers[index], i, outF[i]);
    }
    frameAt += (uint64_t) n;
    if (outputReadyWorks) asio->outputReady();

    QueryPerformanceCounter(&t1);
    QueryPerformanceFrequency(&f);
    uint32_t us = (uint32_t) ((t1.QuadPart - t0.QuadPart) * 1000000 / f.QuadPart);
    if (us > callbackPeakUs) callbackPeakUs = us;
}

ASIOTime *OnBufferTimeInfo(ASIOTime *params, long index, ASIOBool direct)
{
    OnBuffer(index, direct);
    return params;
}

void OnRateChange(ASIOSampleRate) {}

long OnMessage(long selector, long value, void *, double *)
{
    switch (selector) {
    case kSelectorSupported:
        return value == kEngineVersion || value == kResetRequest || value == kResyncRequest ||
               value == kLatenciesChanged || value == kSupportsTimeInfo;
    case kEngineVersion: return 2;
    case kResetRequest:
        fprintf(stderr, "vpedal: the ASIO driver asked for a reset (its settings changed?): restart the virtual pedal\n");
        return 1;
    case kResyncRequest: return 1;
    case kLatenciesChanged: return 1;
    case kSupportsTimeInfo: return 0;  // Plain bufferSwitch is enough
    default: return 0;
    }
}

ASIOCallbacks callbacks = {OnBuffer, OnRateChange, OnMessage, OnBufferTimeInfo};

bool Fail(const char *what)
{
    char msg[128] = {};
    if (asio) asio->getErrorMessage(msg);
    fprintf(stderr, "vpedal: ASIO: %s%s%s\n", what, msg[0] ? ": " : "", msg);
    Asio_Close();
    return false;
}

}  // namespace

void Asio_List()
{
    std::vector<Driver> d = Drivers();
    for (size_t i = 0; i < d.size(); i++) printf("asio %zu %s\n", i, d[i].name.c_str());
}

bool Asio_Open(const AudioOptions &o)
{
    std::vector<Driver> d = Drivers();
    if (o.asio < 0 || o.asio >= (int) d.size()) {
        fprintf(stderr, "vpedal: no such ASIO driver (see --list-devices)\n");
        return false;
    }
    CoInitialize(nullptr);  // ASIO drivers are single-threaded COM objects
    driverName = d[o.asio].name;
    if (FAILED(CoCreateInstance(d[o.asio].clsid, nullptr, CLSCTX_INPROC_SERVER, d[o.asio].clsid, (void **) &asio)) || !asio) {
        asio = nullptr;
        fprintf(stderr, "vpedal: can't load the ASIO driver '%s'\n", driverName.c_str());
        return false;
    }
    HWND window = GetConsoleWindow();
    if (!asio->init(window ? (void *) window : (void *) GetDesktopWindow())) return Fail("the driver didn't start (is the interface plugged in, or in use by a DAW?)");

    if (asio->canSampleRate(kSampleRate) != ASE_OK) return Fail("the interface can't run at 48 kHz");
    ASIOSampleRate rate = 0;
    asio->getSampleRate(&rate);
    if (rate != kSampleRate && asio->setSampleRate(kSampleRate) != ASE_OK) return Fail("can't set 48 kHz");

    long ins = 0, outs = 0;
    asio->getChannels(&ins, &outs);
    if (o.channel >= ins) {
        fprintf(stderr, "vpedal: '%s' has %ld input channels, not %d\n", driverName.c_str(), ins, o.channel + 1);
        Asio_Close();
        return false;
    }
    long mn, mx, pref, gran;
    asio->getBufferSize(&mn, &mx, &pref, &gran);
    bufferSize = pref;  // The driver's own setting (its control panel)

    outCount = outs >= 2 ? 2 : 1;
    buffers[0] = {1, o.channel, {nullptr, nullptr}};
    for (int c = 0; c < outCount; c++) buffers[1 + c] = {0, c, {nullptr, nullptr}};
    if (asio->createBuffers(buffers, 1 + outCount, bufferSize, &callbacks) != ASE_OK) return Fail("can't create the buffers");
    running = false;

    ASIOChannelInfo info{};
    info.channel = o.channel;
    info.isInput = 1;
    asio->getChannelInfo(&info);
    inType = info.type;
    for (int c = 0; c < outCount; c++) {
        info = {};
        info.channel = c;
        info.isInput = 0;
        asio->getChannelInfo(&info);
        outType[c] = info.type;
    }
    if (!TypeKnown(inType) || !TypeKnown(outType[0])) return Fail("unknown sample format");
    inF.assign((size_t) bufferSize, 0.0f);
    outF.assign((size_t) bufferSize, 0.0f);
    asio->getLatencies(&inLatency, &outLatency);
    outputReadyWorks = asio->outputReady() == ASE_OK;
    measuring = o.measure;
    frameAt = 0;
    clickFrame = 0;

    if (asio->start() != ASE_OK) return Fail("can't start");
    running = true;
    printf("audio ASIO '%s' in channel %d of %ld, out 1-%d, 48000 Hz, buffer %ld frames, driver latency %ld + %ld "
           "frames (~%.1f ms round trip)\n",
           driverName.c_str(), o.channel + 1, ins, outCount, bufferSize, inLatency, outLatency,
           1000.0 * (inLatency + outLatency) / kSampleRate);
    return true;
}

void Asio_Close()
{
    if (!asio) return;
    if (running) asio->stop();
    asio->disposeBuffers();
    asio->Release();
    asio = nullptr;
    running = false;
}

bool Asio_Running() { return asio != nullptr && running; }

bool Asio_Stats(AudioStats *s)
{
    if (!Asio_Running()) return false;
    s->latencyMs = (float) (1000.0 * (inLatency + outLatency) / kSampleRate);
    s->ringMs = 0.0f;
    s->underruns = 0;  // ASIO doesn't tell; a slow callback is a dropout, which the load shows
    s->drops = 0;
    s->overflows = 0;
    double periodUs = 1e6 * bufferSize / kSampleRate;
    s->loadPeak = (float) (100.0 * callbackPeakUs.exchange(0) / periodUs);
    s->exclusive = true;
    s->asio = true;
    return true;
}

bool Asio_Measured(float *ms, uint32_t *count, uint32_t *missedCount)
{
    *ms = measuredMs;
    *count = measuredCount;
    *missedCount = missed;
    return Asio_Running() && measuring;
}

#endif  // _WIN32
