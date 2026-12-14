#include "effects/detune/Detune.h"

#include <cmath>

namespace {

const char *const kVoiceLabels[] = {"up", "up+down"};

enum { kCents, kDelay, kVoices, kWindow };
const ParamDesc kParams[] = {
    {"cents",  "Detune", 0.0f,  50.0f, 10.0f, "cents", Curve::Linear},
    {"delay",  "Delay",  0.0f,  50.0f, 10.0f, "ms",    Curve::Linear},
    {"voices", "Voices", 0.0f,  1.0f,  1.0f,  "",      Curve::Stepped, kVoiceLabels},
    {"window", "Window", 20.0f, 80.0f, 40.0f, "ms",    Curve::Log},
};

// The heads never read nearer than this (the delay line's minimum, with room for the cubic)
constexpr float kMinDelay = 3.0f;

// A head's gain at position t (0..1) of its window: 0 around its jump (t = 0), 1 around the middle, with
// smooth ramps of kFade each way between. The other head, half a window away, gets 1 - this. Most of the
// time one head plays alone: two heads at different delays partly cancel while they overlap (a constant
// sin^2 crossfade lost a third of the copies' level, more at small detunes)
constexpr float kFade = 0.125f;  // Each crossfade takes this much of the window's cycle (two per cycle)
inline float Window(float t)
{
    float x = (0.25f + 0.5f * kFade - fabsf(t - 0.5f)) * (1.0f / kFade);
    if (x <= 0.0f) return 0.0f;
    if (x >= 1.0f) return 1.0f;
    return x * x * (3.0f - 2.0f * x);
}

inline float Wrap(float t)
{
    if (t >= 1.0f) return t - 1.0f;
    if (t < 0.0f) return t + 1.0f;
    return t;
}

}  // namespace

const ParamDesc *Detune::Params(size_t &count) const
{
    count = sizeof(kParams) / sizeof(kParams[0]);
    return kParams;
}

void Detune::Init(float sampleRate)
{
    sampleRate_ = sampleRate;
    line_.Clear();
    phase_[0] = 0.0f;
    phase_[1] = 0.5f;  // The two copies' windows apart, so their flutter doesn't line up
    glide_ = 1.0f - expf(-1.0f / (0.05f * sampleRate));
    delay_ = -1.0f;    // The first Update jumps straight to its value
}

void Detune::Update(const float *p, const Context &)
{
    float ms = sampleRate_ / 1000.0f;
    voices_ = lroundf(p[kVoices]) == 1 ? 2 : 1;
    window_ = p[kWindow] * ms;
    // Keep the longest read inside the line
    float maxDelay = DelayLine<16384>::kMaxDelay - window_ - kMinDelay - 1.0f;
    delayTarget_ = fminf(p[kDelay] * ms, maxDelay);
    if (delay_ < 0.0f) delay_ = delayTarget_;
    float ratio = exp2f(p[kCents] / 1200.0f);
    inc_[0] = (1.0f - ratio) / window_;          // Up: the delay shrinks
    inc_[1] = (1.0f - 1.0f / ratio) / window_;   // Down: it grows
}

void Detune::Process(float *buf, size_t frames)
{
    const float copyGain = 0.5f / (float) voices_;
    for (size_t i = 0; i < frames; i++) {
        delay_ += glide_ * (delayTarget_ - delay_);
        float base = kMinDelay + delay_;
        float wet = 0.0f;
        for (int v = 0; v < voices_; v++) {
            float a = phase_[v];
            float b = Wrap(a + 0.5f);
            float ga = Window(a);
            wet += ga * line_.Read(base + a * window_) + (1.0f - ga) * line_.Read(base + b * window_);
            phase_[v] = Wrap(a + inc_[v]);
        }
        float dry = buf[i];
        line_.Write(dry);
        buf[i] = 0.5f * dry + copyGain * wet;
    }
}
