#include "lib/mod/Envelope.h"

#include <cmath>

namespace {

const char *const kOnLabels[] = {"off", "on"};
const char *const kModeLabels[] = {"shot", "gate"};
const char *const kRetrigLabels[] = {"always", "when-idle"};
const char *const kCurveLabels[] = {"linear", "fast", "slow", "s-curve"};
enum { kLinear, kFast, kSlow, kSCurve };

enum { kOn, kLevel, kRearm, kMode, kRetrig, kAttack, kACurve, kPeak, kHold, kHoldEnd, kHCurve, kRelease, kRCurve };
const ParamDesc kParams[] = {
    {"on",      "On",            0.0f,   1.0f,    1.0f,   "",   Curve::Stepped, kOnLabels},
    {"level",   "Trigger level", -80.0f, 0.0f,    -40.0f, "dB", Curve::Linear},
    {"rearm",   "Re-arm",        1.0f,   24.0f,   6.0f,   "dB", Curve::Linear},
    {"mode",    "Mode",          0.0f,   1.0f,    0.0f,   "",   Curve::Stepped, kModeLabels},
    {"retrig",  "Retrigger",     0.0f,   1.0f,    0.0f,   "",   Curve::Stepped, kRetrigLabels},
    {"attack",  "Attack",        0.1f,   2000.0f, 5.0f,   "ms", Curve::Log},
    {"acurve",  "Attack curve",  0.0f,   3.0f,    0.0f,   "",   Curve::Stepped, kCurveLabels},
    {"peak",    "Peak",          0.0f,   1.0f,    1.0f,   "",   Curve::Linear},
    {"hold",    "Hold",          0.0f,   1000.0f, 30.0f,  "ms", Curve::Linear},
    {"holdend", "Hold end",      0.0f,   1.0f,    1.0f,   "",   Curve::Linear},
    {"hcurve",  "Hold curve",    0.0f,   3.0f,    0.0f,   "",   Curve::Stepped, kCurveLabels},  // Linear: as before it had a setting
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
    stage_ = StageId::Idle;
    value_ = 0.0f;
    armed_ = true;
}

void Envelope::Update(const float *p, const Context &)
{
    float ms = sampleRate_ / 1000.0f;
    on_ = lroundf(p[kOn]) == 1;
    levelPow_ = ToPow(p[kLevel]);
    rearmPow_ = ToPow(p[kLevel] - p[kRearm]);
    gate_ = lroundf(p[kMode]) == 1;
    whenIdle_ = lroundf(p[kRetrig]) == 1;
    attack_ = p[kAttack] * ms;
    hold_ = p[kHold] * ms;
    release_ = p[kRelease] * ms;
    peak_ = p[kPeak];
    holdEnd_ = p[kHoldEnd];
    aCurve_ = (int) lroundf(p[kACurve]);
    hCurve_ = (int) lroundf(p[kHCurve]);
    rCurve_ = (int) lroundf(p[kRCurve]);
}

void Envelope::Process(const float *power, const bool *settled, size_t frames)
{
    fired_ = false;
    if (!on_) {  // Off: no triggers, output 0; it starts from idle when turned back on
        stage_ = StageId::Idle;
        armed_ = true;
        value_ = 0.0f;
        return;
    }
    for (size_t i = 0; i < frames; i++) {
        float pow = power[i];
        // Fire rising through the level; re-arm below the re-arm line
        if (pow >= levelPow_) {
            if (armed_ && whenIdle_ && stage_ != StageId::Idle) {
                armed_ = false;  // Busy: this trigger is ignored, not saved for when the envelope ends
            } else if (armed_) {
                armed_ = false;
                fired_ = true;
                from_ = Current();  // Attack from wherever the output is, so a retrigger doesn't click
                stage_ = StageId::Attack;
                t_ = 0.0f;
            }
        } else if (pow < rearmPow_ && settled[i]) {
            armed_ = true;
        }
        // Gate mode: the hold doesn't start moving while the input stays above the re-arm line (or while the
        // detector refills after a reset, when it can't tell)
        if (gate_ && stage_ == StageId::Hold && (pow >= rearmPow_ || !settled[i])) t_ = 0.0f;
        Tick();
    }
    value_ = Current();
}

void Envelope::Tick()
{
    if (stage_ == StageId::Idle) return;
    t_ += 1.0f;
    if (stage_ == StageId::Attack && t_ >= attack_) { stage_ = StageId::Hold; t_ = 0.0f; }
    if (stage_ == StageId::Hold && t_ >= hold_) { stage_ = StageId::Release; t_ = 0.0f; from_ = holdEnd_; }
    if (stage_ == StageId::Release && t_ >= release_) stage_ = StageId::Idle;
}

float Envelope::Current() const
{
    switch (stage_) {
    case StageId::Attack:  return from_ + (peak_ - from_) * Shape(aCurve_, t_ / attack_);
    case StageId::Hold:    return hold_ > 0.0f ? peak_ + (holdEnd_ - peak_) * Shape(hCurve_, t_ / hold_) : holdEnd_;
    case StageId::Release: return from_ * (1.0f - Shape(rCurve_, t_ / release_));
    default:               return 0.0f;
    }
}
