#include "effects/funbox/FbVenus.h"

#include <cmath>

#include "lib/dsp/SinCycle.h"

namespace {

const char *const kOffOn[] = {"off", "on"};
const char *const kOctaveLabels[] = {"up", "down", "both"};
enum { kDecay, kDamp, kShimmer, kOctave, kDetune, kFreeze };
const ParamDesc kParams[] = {
    {"decay", "Decay", 0.3f, 30.0f, 4.0f, "s", Curve::Log},
    {"damp", "Damp", 200.0f, 16000.0f, 3000.0f, "Hz", Curve::Log},
    {"shimmer", "Shimmer", 0.0f, 1.0f, 0.15f, "", Curve::Linear},
    {"octave", "Octave", 0.0f, 2.0f, 0.0f, "", Curve::Stepped, kOctaveLabels},
    {"detune", "Detune", 0.0f, 1.0f, 0.1f, "", Curve::Linear},
    {"freeze", "Freeze", 0.0f, 1.0f, 0.0f, "", Curve::Stepped, kOffOn},
};

constexpr float kIn = 4.0f;  // How loud the input's energy goes in

}  // namespace

const ParamDesc *FbVenus::Params(size_t &count) const
{
    count = sizeof(kParams) / sizeof(kParams[0]);
    return kParams;
}

void FbVenus::Init(float sampleRate)
{
    sampleRate_ = sampleRate;
    stft_.Init();
    for (float &e : energy_) e = 0.0f;
    decay_ = 0.0f;
    random_ = 1;
}

void FbVenus::Update(const float *p, const Context &)
{
    if (decay_ != p[kDecay]) {  // 60 dB in that time
        decay_ = p[kDecay];
        keep_ = expf(-13.8155f * (float) Spectrum::kHop / (decay_ * sampleRate_));
    }
    damp_ = p[kDamp] * (float) kSize / sampleRate_;
    const int octave = (int) lroundf(p[kOctave]);
    const float share = 0.03f * p[kShimmer];
    up_ = octave == 0 ? share : octave == 2 ? 0.5f * share : 0.0f;
    down_ = octave == 1 ? share : octave == 2 ? 0.5f * share : 0.0f;
    leak_ = 0.1f * p[kDetune];
    frozen_ = p[kFreeze] >= 0.5f;
}

void FbVenus::Process(float *buf, size_t frames)
{
    stft_.Process(buf, frames, [this](size_t bin, float &re, float &im) {
        float &e = energy_[bin];
        float amp = sqrtf(e);
        if ((float) bin > damp_) amp *= damp_ / (float) bin;
        if (!frozen_) {
            // What moves leaves here, so it can't build up
            const bool canUp = 2 * bin < kSize / 2, canDown = bin > 10;
            const float up = canUp ? up_ * e : 0.0f, down = canDown ? down_ * e : 0.0f, leak = leak_ * e;
            e = keep_ * (e - up - down - leak + kIn * (1.0f - keep_) * (re * re + im * im));
            if (canUp) {
                energy_[2 * bin] += 0.5f * up;
                energy_[2 * bin - 1] += 0.25f * up;
                energy_[2 * bin + 1] += 0.25f * up;
            }
            if (canDown) energy_[bin / 2] += down;
            if (bin > 1) energy_[bin - 1] += 0.5f * leak;
            energy_[bin + 1] += 0.5f * leak;
        }
        // Each frame at a random phase: the notes' attacks are gone, only their colour is left
        random_ = 1664525u * random_ + 1013904223u;
        const float phase = (float) (random_ >> 8) * (1.0f / 16777216.0f);
        re = amp * SinCycle(phase + 0.25f);
        im = amp * SinCycle(phase);
    });
}
