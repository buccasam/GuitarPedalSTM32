/* loopback: plays a sound out of the audio interface and records what comes back, for hwtest.py --audio: the interface's
 * output goes to the pedal's input, and the pedal's output to one of the interface's.
 *
 * Build it once, in tools/bench: gcc -O3 -ffast-math -I../../deps/miniaudio loopback.c -o build/loopback.exe -lm
 *
 *   loopback list
 *   loopback <device name part> <in.f32> <out.f32>
 *   loopback quiet <device name part> <seconds>
 *       waits, up to that long, until nothing else on this PC has played to the device for a second (it would reach the
 *       pedal too). Measures its level only. Exit code 0: quiet
 *   loopback compare <recorded.f32> <1 or 2: its channel> <reference.f32>
 *       lines the two up and prints: delay (samples), correlation (-1..1), recorded and reference level (dBFS), and how far
 *       apart their levels are in each octave from 62 Hz to 8 kHz (dB, where either is above -70 dBFS)
 *
 * Files are raw 32-bit floats at 48 kHz: in, mono (played on every output); out, 2 channels (inputs 1 and 2). */
#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Recorded for this long after the sound: it comes back late */
enum { kTail = 24000 };

static float *play, *rec;
static volatile ma_uint32 played, recorded, total;

/* Two devices, each at its own pace: as one (miniaudio's duplex), they drop samples now and then to stay together */
static void onPlay(ma_device *d, void *out, const void *in, ma_uint32 frames)
{
    float *o = (float *) out;
    (void) in;
    for (ma_uint32 f = 0; f < frames; f++) {
        const float x = played < total ? play[played++] : 0.0f;
        for (ma_uint32 c = 0; c < d->playback.channels; c++) *o++ = x;
    }
}

static void onRecord(ma_device *d, void *out, const void *in, ma_uint32 frames)
{
    const float *i = (const float *) in;
    (void) out;
    for (ma_uint32 f = 0; f < frames && recorded < total; f++, recorded++) {
        rec[2 * recorded] = i[f * d->capture.channels];
        rec[2 * recorded + 1] = d->capture.channels > 1 ? i[f * d->capture.channels + 1] : 0.0f;
    }
}

static float *load(const char *path, ma_uint32 *n)
{
    FILE *f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "no %s\n", path); exit(1); }
    fseek(f, 0, SEEK_END);
    *n = (ma_uint32) (ftell(f) / 4);
    rewind(f);
    float *x = malloc(*n * 4 + 4);
    if (fread(x, 4, *n, f) != *n) exit(1);
    fclose(f);
    return x;
}

static double level(const float *x, int n)
{
    double s = 1e-20;
    for (int i = 0; i < n; i++) s += (double) x[i] * x[i];
    return 10.0 * log10(s / n);
}

/* x through a bandpass an octave wide, twice */
static double bandLevel(const float *x, int n, double hz)
{
    const double w = 2.0 * 3.14159265358979 * hz / 48000.0, a = sin(w) / (2.0 * 1.414), a0 = 1.0 + a;
    const double b = a / a0, a1 = -2.0 * cos(w) / a0, a2 = (1.0 - a) / a0;
    double s = 1e-20, z[2][2] = {{0}};
    for (int i = 0; i < n; i++) {
        double v = x[i];
        for (int k = 0; k < 2; k++) {
            const double y = b * v + z[k][0];
            z[k][0] = -a1 * y + z[k][1];
            z[k][1] = -b * v - a2 * y;
            v = y;
        }
        s += v * v;
    }
    return 10.0 * log10(s / n);
}

static int compare(char **argv)
{
    ma_uint32 n2, nRef;
    float *both = load(argv[2], &n2), *ref = load(argv[4], &nRef);
    int n = (int) (n2 / 2), side = atoi(argv[3]) - 1, maxLag = kTail;
    for (int i = 0; i < n; i++) both[i] = both[2 * i + side];
    int len = n - maxLag < (int) nRef ? n - maxLag : (int) nRef, best = 0;
    double bestC = 0.0, rr = 1e-20;
    for (int i = 0; i < len; i++) rr += (double) ref[i] * ref[i];
    for (int lag = 0; lag < maxLag; lag++) {
        float xy = 0.0f, xx = 1e-20f;
        for (int i = 0; i < len; i++) { xy += both[i + lag] * ref[i]; xx += both[i + lag] * both[i + lag]; }
        const double c = xy / sqrt(rr * xx);
        if (fabs(c) > fabs(bestC)) { bestC = c; best = lag; }
    }
    printf("delay %d corr %.3f rec %.1f ref %.1f bands", best, bestC, level(both + best, len), level(ref, len));
    for (double hz = 62.5; hz < 9000.0; hz *= 2.0) {
        const double a = bandLevel(both + best, len, hz), b = bandLevel(ref, len, hz);
        if (a > -70.0 || b > -70.0) printf(" %.0f:%+.1f", hz, a - b);
    }
    printf("\n");
    return 0;
}

static volatile float loudest;

static void onOutput(ma_device *d, void *out, const void *in, ma_uint32 frames)
{
    const float *i = (const float *) in;
    (void) out;
    for (ma_uint32 f = 0; f < frames * d->capture.channels; f++) if (fabsf(i[f]) > loudest) loudest = fabsf(i[f]);
}

static int quiet(ma_context *context, const ma_device_id *id, double seconds)
{
    ma_device_config in = ma_device_config_init(ma_device_type_loopback);  /* What the device is playing */
    in.capture.pDeviceID = id;
    in.capture.format = ma_format_f32;
    in.dataCallback = onOutput;
    ma_device d;
    if (ma_device_init(context, &in, &d) != MA_SUCCESS || ma_device_start(&d) != MA_SUCCESS) return 2;
    int still = 0;
    for (double t = 0.0; t < seconds + 1.0 && still < 10; t += 0.1) {
        loudest = 0.0f;
        ma_sleep(100);
        still = loudest < 1e-4f ? still + 1 : 0;
    }
    ma_device_uninit(&d);
    return still < 10;
}

int main(int argc, char **argv)
{
    if (argc == 5 && strcmp(argv[1], "compare") == 0) return compare(argv);
    ma_context context;
    ma_device_info *outs, *ins;
    ma_uint32 nOuts, nIns;
    if (ma_context_init(NULL, 0, NULL, &context) != MA_SUCCESS || ma_context_get_devices(&context, &outs, &nOuts, &ins, &nIns) != MA_SUCCESS) {
        fprintf(stderr, "no audio\n");
        return 1;
    }
    if (argc < 4) {
        for (ma_uint32 k = 0; k < nOuts; k++) printf("out %s%s\n", outs[k].name, outs[k].isDefault ? " (default)" : "");
        for (ma_uint32 k = 0; k < nIns; k++) printf("in  %s%s\n", ins[k].name, ins[k].isDefault ? " (default)" : "");
        return 0;
    }
    if (strcmp(argv[1], "quiet") == 0) {
        for (ma_uint32 k = 0; k < nOuts; k++) if (strstr(outs[k].name, argv[2])) return quiet(&context, &outs[k].id, atof(argv[3]));
        return 2;
    }
    ma_device_config out = ma_device_config_init(ma_device_type_playback), in = ma_device_config_init(ma_device_type_capture);
    for (ma_uint32 k = 0; k < nOuts; k++) if (strstr(outs[k].name, argv[1])) out.playback.pDeviceID = &outs[k].id;
    for (ma_uint32 k = 0; k < nIns; k++) if (strstr(ins[k].name, argv[1])) in.capture.pDeviceID = &ins[k].id;
    if (!out.playback.pDeviceID || !in.capture.pDeviceID) {
        fprintf(stderr, "no input and output called '%s'\n", argv[1]);
        return 1;
    }
    FILE *f = fopen(argv[2], "rb");
    if (!f) return 1;
    fseek(f, 0, SEEK_END);
    total = (ma_uint32) (ftell(f) / 4);
    rewind(f);
    play = calloc(total + kTail, 4);
    if (fread(play, 4, total, f) != total) return 1;
    fclose(f);
    total += kTail;
    rec = calloc(total, 8);
    out.playback.format = in.capture.format = ma_format_f32;
    out.playback.channels = in.capture.channels = 2;
    out.sampleRate = in.sampleRate = 48000;
    out.periodSizeInMilliseconds = in.periodSizeInMilliseconds = 20;
    out.periods = in.periods = 4;
    out.dataCallback = onPlay;
    in.dataCallback = onRecord;
    ma_device player, recorder;
    if (ma_device_init(&context, &in, &recorder) != MA_SUCCESS || ma_device_init(&context, &out, &player) != MA_SUCCESS ||
        ma_device_start(&recorder) != MA_SUCCESS || ma_device_start(&player) != MA_SUCCESS) {
        fprintf(stderr, "can't open the device\n");
        return 1;
    }
    for (int waited = 0; recorded < total && waited < (int) (total / 48) + 3000; waited += 20) ma_sleep(20);
    ma_device_uninit(&player);
    ma_device_uninit(&recorder);
    f = fopen(argv[3], "wb");
    fwrite(rec, 8, total, f);
    fclose(f);
    return recorded < total;
}
