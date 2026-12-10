#include "lib/mod/Envelope.h"

#include <cmath>

namespace {

const char *const kModeLabels[] = {"shot", "gate"};
const char *const kCurveLabels[] = {"linear", "fast", "slow", "s-curve"};
enum { kLinear, kFast, kSlow, kSCurve };

enum { kWindow, kLayersParam, kMode, kRearm, kCommonCount };
enum { kLevel, kAttack, kHold, kRelease, kACurve, kRCurve, kPeak, kPerLayer };

#define ENV_LAYER(n, level, peak)                                                         \
    {"level" #n,   "Level " #n,   -80.0f, 0.0f,    level, "dB", Curve::Linear},           \
    {"attack" #n,  "Attack " #n,  0.1f,   2000.0f, 5.0f,  "ms", Curve::Log},              \
    {"hold" #n,    "Hold " #n,    0.0f,   1000.0f, 30.0f, "ms", Curve::Linear},           \
    {"release" #n, "Release " #n, 1.0f,   5000.0f, 300.0f, "ms", Curve::Log},             \
    {"acurve" #n,  "Attack curve " #n, 0.0f, 3.0f, 0.0f,  "",   Curve::Stepped, kCurveLabels}, \
    {"rcurve" #n,  "Release curve " #n, 0.0f, 3.0f, 1.0f, "",   Curve::Stepped, kCurveLabels}, \
    {"peak" #n,    "Peak " #n,    0.0f,   1.0f,    peak,  "",   Curve::Linear}

const ParamDesc kParams[] = {
    {"window", "RMS window", 1.0f, 50.0f, 5.0f, "ms", Curve::Log},
    {"layers", "Layers", 1.0f, 3.0f, 1.0f, "", Curve::Stepped},
    {"mode", "Mode", 0.0f, 1.0f, 0.0f, "", Curve::Stepped, kModeLabels},
    {"rearm", "Re-arm", 1.0f, 24.0f, 6.0f, "dB", Curve::Linear},
    ENV_LAYER(1, -40.0f, 0.4f),
    ENV_LAYER(2, -25.0f, 0.7f),
    ENV_LAYER(3, -12.0f, 1.0f),
};
static_assert(sizeof(kParams) / sizeof(kParams[0]) == kCommonCount + Envelope::kLayers * kPerLayer, "params");

float Shape(int curve, float t)
{
    if (t <= 0.0f) return 0.0f;
    if (t >= 1.0f) return 1.0f;
    constexpr float k = 5.0f;
    const float norm = 1.0f / (1.0f - expf(-k));
    switch (curve) {
    case kFast:   return (1.0f - expf(-k * t)) * norm;
    case kSlow:   return 1.0f - (1.0f - expf(-k * (1.0f - t))) * norm;
    case kSCurve: return t * t * (3.0f - 2.0f * t);
    default:      return t;
    }
}

float ToPow(float db) { return powf(10.0f, db / 10.0f); }

}  // namespace

const ParamDesc *Envelope::Params(size_t &count) const
{
    count = sizeof(kParams) / sizeof(kParams[0]);
    return kParams;
}

void Envelope::Init(float sampleRate)
{
    sampleRate_ = sampleRate;
    for (float &s : squares_) s = 0.0f;
    sum_ = 0.0;
    at_ = 0;
    stage_ = StageId::Idle;
    layer_ = 0;
    value_ = 0.0f;
}

void Envelope::Update(const float *p, const Context &)
{
    size_t window = (size_t) lroundf(p[kWindow] * sampleRate_ / 1000.0f);
    window = window < 1 ? 1 : window > kMaxWindow ? kMaxWindow : window;
    if (window != window_) {
        // The window's sum again, over its new length: the last `window` squares
        window_ = window;
        sum_ = 0.0;
        for (size_t i = 1; i <= window_; i++) sum_ += squares_[(at_ + kMaxWindow - i) % kMaxWindow];
    }
    layers_ = (int) lroundf(p[kLayersParam]);
    gate_ = lroundf(p[kMode]) == 1;
    float ms = sampleRate_ / 1000.0f;
    for (int n = 0; n < kLayers; n++) {
        const float *l = p + kCommonCount + n * kPerLayer;
        LayerSettings &s = set_[n];
        s.levelPow = ToPow(l[kLevel]);
        s.rearmPow = ToPow(l[kLevel] - p[kRearm]);
        s.attack = l[kAttack] * ms;
        s.hold = l[kHold] * ms;
        s.release = l[kRelease] * ms;
        s.peak = l[kPeak];
        s.aCurve = (int) lroundf(l[kACurve]);
        s.rCurve = (int) lroundf(l[kRCurve]);
    }
}

void Envelope::Process(const float *in, size_t frames)
{
    const float inv = 1.0f / (float) window_;
    for (size_t i = 0; i < frames; i++) {
        // Sliding sum of squares: add the new sample, drop the one leaving the window
        float sq = 0.5f * Quadrature(in[i]);  // Halved: a sine's level is then its RMS, as usual
        size_t leaving = (at_ + kMaxWindow - window_) % kMaxWindow;
        sum_ += (double) sq - (double) squares_[leaving];
        if (sum_ < 0.0) sum_ = 0.0;
        squares_[at_] = sq;
        at_ = (at_ + 1) % kMaxWindow;
        float pow = (float) sum_ * inv;
        if (pow > maxPow_) maxPow_ = pow;

        // Layers fire rising through their level; the highest that fires wins
        int fire = 0;
        for (int n = 0; n < layers_; n++) {
            if (pow >= set_[n].levelPow) {
                if (armed_[n]) { armed_[n] = false; fire = n + 1; }
            } else if (pow < set_[n].rearmPow) {
                armed_[n] = true;
            }
        }
        if (fire) Fire(fire);

        // Gate mode: the hold doesn't start counting while the input stays above the layer's re-arm level
        if (gate_ && stage_ == StageId::Hold && pow >= set_[layer_ - 1].rearmPow) t_ = 0.0f;
        Advance(1);
    }
    value_ = Advance(0);
}

float Envelope::Quadrature(float x)
{
    float i = x, q = qDelay_;
    qDelay_ = x;
    for (Allpass &a : pathI_) i = a.Run(i);
    for (Allpass &a : pathQ_) q = a.Run(q);
    return i * i + q * q;
}

void Envelope::Fire(int layer)
{
    bool rising = stage_ == StageId::Attack || stage_ == StageId::Hold;
    if (rising && layer < layer_) return;  // A higher layer is playing
    from_ = Advance(0);
    layer_ = layer;
    stage_ = StageId::Attack;
    t_ = 0.0f;
}

float Envelope::Advance(size_t frames)
{
    if (stage_ == StageId::Idle) return 0.0f;
    const LayerSettings &s = set_[layer_ - 1];
    t_ += (float) frames;
    if (stage_ == StageId::Attack && t_ >= s.attack) { stage_ = StageId::Hold; t_ = 0.0f; }
    if (stage_ == StageId::Hold && t_ >= s.hold) { stage_ = StageId::Release; t_ = 0.0f; from_ = s.peak; }
    if (stage_ == StageId::Release && t_ >= s.release) { stage_ = StageId::Idle; layer_ = 0; return 0.0f; }
    switch (stage_) {
    case StageId::Attack:  return from_ + (s.peak - from_) * Shape(s.aCurve, t_ / s.attack);
    case StageId::Hold:    return s.peak;
    case StageId::Release: return from_ * (1.0f - Shape(s.rCurve, t_ / s.release));
    default:               return 0.0f;
    }
}

float Envelope::LevelDb() const
{
    double pow = sum_ / (double) window_;
    return pow > 1e-12 ? 10.0f * log10f((float) pow) : -120.0f;
}

float Envelope::PeakLevelDb()
{
    float pow = maxPow_;
    maxPow_ = 0.0f;
    return pow > 1e-12f ? 10.0f * log10f(pow) : -120.0f;
}
