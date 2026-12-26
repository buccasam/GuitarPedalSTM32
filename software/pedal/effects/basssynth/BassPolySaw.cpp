#include "effects/basssynth/BassPolySaw.h"

#include <cmath>

namespace {

const char *const kStartLabels[] = {"none", "dry"};
const char *const kOctaveLabels[] = {"-1", "0"};

enum { kStart, kFloor, kOctave, kTone, kLevel, kDry };
const ParamDesc kParams[] = {
    {"start",  "Start",  0.0f,   1.0f,     1.0f,    "",   Curve::Stepped, kStartLabels},
    {"floor",  "Floor",  -40.0f, -6.0f,    -15.0f,  "dB", Curve::Linear},
    {"octave", "Octave", -1.0f,  0.0f,     0.0f,    "",   Curve::Stepped, kOctaveLabels},
    {"tone",   "Tone",   100.0f, 12000.0f, 6000.0f, "Hz", Curve::Log},
    {"level",  "Level",  -24.0f, 12.0f,    0.0f,    "dB", Curve::Linear},
    {"dry",    "Dry",    0.0f,   1.0f,     0.0f,    "",   Curve::Linear},
};

constexpr float kLowHz = 36.0f;
constexpr float kWidth = 0.12f;     // Each stage's bandwidth, as a share of its centre (~2 semitones)
constexpr int   kChooseEvery = 32;  // Samples between decisions on which bands are notes
constexpr float kGate = 3e-4f;      // A band quieter than this (about -70 dBFS) is never a note

inline float Blep(float t, float dt)
{
    if (t < dt) {
        t /= dt;
        return t + t - t * t - 1.0f;
    }
    if (t > 1.0f - dt) {
        t = (t - 1.0f) / dt;
        return t * t + t + t + 1.0f;
    }
    return 0.0f;
}

}  // namespace

PEDAL_COLD const ParamDesc *BassPolySaw::Params(size_t &count) const
{
    count = sizeof(kParams) / sizeof(kParams[0]);
    return kParams;
}

PEDAL_COLD void BassPolySaw::Init(float sampleRate)
{
    sampleRate_ = sampleRate;
    for (int k = 0; k < kBands; k++) {
        Band &b = bands_[k];
        b = Band();
        const float f = kLowHz * exp2f((float) k / 6.0f);
        const float r = expf(-3.14159265f * kWidth * f / sampleRate);
        const float w = 6.28318531f * f / sampleRate;
        b.cr = r * cosf(w);
        b.ci = r * sinf(w);
        b.g = 1.0f - r;
        b.ar = b.ai = b.br = b.bi = 0.0f;
        b.inc = f / sampleRate;
    }
    magCoef_ = 1.0f - expf(-1.0f / (0.003f * sampleRate));
    upStep_ = (float) kChooseEvery / (0.005f * sampleRate);
    downStep_ = (float) kChooseEvery / (0.015f * sampleRate);
    envRelease_ = expf(-1.0f / (0.06f * sampleRate));
    env_ = 0.0f;
    count_ = 0;
    toneHz_ = -1.0f;
    tone_.Reset();
}

PEDAL_COLD void BassPolySaw::Update(const float *p, const Context &)
{
    start_ = (int) lroundf(p[kStart]);
    floor_ = powf(10.0f, p[kFloor] / 20.0f);
    octave_ = (int) lroundf(p[kOctave]);
    level_ = levelDb_(p[kLevel]);
    dry_ = p[kDry];
    if (p[kTone] != toneHz_) {
        toneHz_ = p[kTone];
        tone_.Set(FilterType::Lowpass, toneHz_, 0.707f, sampleRate_);
    }
}

// Which bands are notes: peaks among their neighbours, above the floor, and not a harmonic of a lower one
void BassPolySaw::Choose()
{
    float loudest = 0.0f;
    for (const Band &b : bands_) loudest = fmaxf(loudest, b.mag);
    static const float kHarmonic[] = {6.0f, 9.51f, 12.0f, 13.93f, 15.51f, 16.84f, 18.0f};  // 6 log2(h), h = 2..8
    for (int k = 0; k < kBands; k++) {
        Band &b = bands_[k];
        const float below = k > 0 ? bands_[k - 1].mag : 0.0f, above = k + 1 < kBands ? bands_[k + 1].mag : 0.0f;
        bool on = b.mag >= below && b.mag > above && b.mag >= floor_ * loudest && b.mag > kGate;
        for (int j = 0; on && j < k; j++) {
            if (!bands_[j].on) continue;
            for (float h : kHarmonic) {
                if (fabsf((float) k - ((float) j + h)) <= 1.0f && b.mag < 4.0f * bands_[j].mag) {
                    on = false;
                    break;
                }
            }
        }
        b.on = on;
        b.weight = on ? fminf(1.0f, b.weight + upStep_) : fmaxf(0.0f, b.weight - downStep_);
    }
}

PEDAL_COLD int BassPolySaw::Playing(float *midi, float *level, int most) const
{
    int n = 0;
    for (int k = 0; k < kBands && n < most; k++) {
        if (bands_[k].weight <= 0.0f) continue;
        midi[n] = 69.0f + 12.0f * log2f(kLowHz * exp2f((float) k / 6.0f) / 440.0f);
        level[n] = bands_[k].weight * bands_[k].mag;
        n++;
    }
    return n;
}

void BassPolySaw::Process(float *buf, size_t frames)
{
    for (size_t i = 0; i < frames; i++) {
        const float x = buf[i];
        const float ax = fabsf(x);
        env_ = ax > env_ ? ax : env_ * envRelease_;
        float out = 0.0f, heard = 0.0f;
        for (Band &b : bands_) {
            // Two complex one-poles in a row
            const float ar = b.g * x + b.cr * b.ar - b.ci * b.ai;
            const float ai = b.cr * b.ai + b.ci * b.ar;
            b.ar = ar;
            b.ai = ai;
            const float br = b.g * ar + b.cr * b.br - b.ci * b.bi;
            const float bi = b.g * ai + b.cr * b.bi + b.ci * b.br;
            b.br = br;
            b.bi = bi;
            const float m2 = br * br + bi * bi;
            if (b.weight <= 0.0f && m2 < kGate * kGate * 0.0625f) {
                b.mag += magCoef_ * (0.0f - b.mag);
                continue;
            }
            const float m = 2.0f * sqrtf(m2);  // A band holds the positive half of a real sine: half its size
            b.mag += magCoef_ * (m - b.mag);
            if (b.weight <= 0.0f) continue;
            // Its angle, as a saw's position 0..1
            float t = atan2f(bi, br) * 0.15915494f + 0.5f;
            const bool wrapped = t < b.lastT - 0.5f;
            b.lastT = t;
            float dt = b.inc;
            if (octave_ < 0) {
                if (wrapped) b.halfSign = -b.halfSign;
                t = 0.5f * t + (b.halfSign > 0.0f ? 0.0f : 0.5f);
                dt *= 0.5f;
            }
            const float saw = 2.0f * t - 1.0f - Blep(t, dt);
            out += b.weight * b.mag * saw;
            heard += b.weight * b.mag;
        }
        if (++count_ >= kChooseEvery) {
            count_ = 0;
            Choose();
        }
        // The start sound: the bass itself, until the saws have come in
        if (start_ == 1) {
            const float left = 1.0f - fminf(1.0f, 2.0f * heard / (env_ + 1e-6f));
            out += left * x;
        }
        buf[i] = tone_.Process(out * level_) + dry_ * x;
    }
}
