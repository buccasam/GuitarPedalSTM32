#include "lib/mod/Envelope.h"

#include <cmath>

namespace {

const char *const kModeLabels[] = {"shot", "gate"};
const char *const kCurveLabels[] = {"linear", "fast", "slow", "s-curve"};
enum { kLinear, kFast, kSlow, kSCurve };

enum { kWindow, kLevel, kRearm, kMode, kAttack, kACurve, kPeak, kHold, kHoldEnd, kRelease, kRCurve };
const ParamDesc kParams[] = {
    {"window",  "RMS window",    1.0f,   50.0f,   5.0f,   "ms", Curve::Log},
    {"level",   "Trigger level", -80.0f, 0.0f,    -40.0f, "dB", Curve::Linear},
    {"rearm",   "Re-arm",        1.0f,   24.0f,   6.0f,   "dB", Curve::Linear},
    {"mode",    "Mode",          0.0f,   1.0f,    0.0f,   "",   Curve::Stepped, kModeLabels},
    {"attack",  "Attack",        0.1f,   2000.0f, 5.0f,   "ms", Curve::Log},
    {"acurve",  "Attack curve",  0.0f,   3.0f,    0.0f,   "",   Curve::Stepped, kCurveLabels},
    {"peak",    "Peak",          0.0f,   1.0f,    1.0f,   "",   Curve::Linear},
    {"hold",    "Hold",          0.0f,   1000.0f, 30.0f,  "ms", Curve::Linear},
    {"holdend", "Hold end",      0.0f,   1.0f,    1.0f,   "",   Curve::Linear},
    {"release", "Release",       1.0f,   5000.0f, 300.0f, "ms", Curve::Log},
    {"rcurve",  "Release curve", 0.0f,   3.0f,    1.0f,   "",   Curve::Stepped, kCurveLabels},
};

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
    float ms = sampleRate_ / 1000.0f;
    levelPow_ = ToPow(p[kLevel]);
    rearmPow_ = ToPow(p[kLevel] - p[kRearm]);
    gate_ = lroundf(p[kMode]) == 1;
    attack_ = p[kAttack] * ms;
    hold_ = p[kHold] * ms;
    release_ = p[kRelease] * ms;
    peak_ = p[kPeak];
    holdEnd_ = p[kHoldEnd];
    aCurve_ = (int) lroundf(p[kACurve]);
    rCurve_ = (int) lroundf(p[kRCurve]);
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

        // Fire rising through the level; re-arm below the re-arm line
        if (pow >= levelPow_) {
            if (armed_) {
                armed_ = false;
                from_ = Current();  // Attack from wherever the output is, so a retrigger doesn't click
                stage_ = StageId::Attack;
                t_ = 0.0f;
            }
        } else if (pow < rearmPow_) {
            armed_ = true;
        }

        // Gate mode: the hold doesn't start moving while the input stays above the re-arm line
        if (gate_ && stage_ == StageId::Hold && pow >= rearmPow_) t_ = 0.0f;
        Tick(1);
    }
    value_ = Current();
}

float Envelope::Quadrature(float x)
{
    float i = x, q = qDelay_;
    qDelay_ = x;
    for (Allpass &a : pathI_) i = a.Run(i);
    for (Allpass &a : pathQ_) q = a.Run(q);
    return i * i + q * q;
}

void Envelope::Tick(size_t frames)
{
    if (stage_ == StageId::Idle) return;
    t_ += (float) frames;
    if (stage_ == StageId::Attack && t_ >= attack_) { stage_ = StageId::Hold; t_ = 0.0f; }
    if (stage_ == StageId::Hold && t_ >= hold_) { stage_ = StageId::Release; t_ = 0.0f; from_ = holdEnd_; }
    if (stage_ == StageId::Release && t_ >= release_) stage_ = StageId::Idle;
}

float Envelope::Current() const
{
    switch (stage_) {
    case StageId::Attack:  return from_ + (peak_ - from_) * Shape(aCurve_, t_ / attack_);
    case StageId::Hold:    return hold_ > 0.0f ? peak_ + (holdEnd_ - peak_) * (t_ / hold_) : holdEnd_;
    case StageId::Release: return from_ * (1.0f - Shape(rCurve_, t_ / release_));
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
