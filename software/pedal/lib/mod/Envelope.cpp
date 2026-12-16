#include "lib/mod/Envelope.h"

#include <cmath>

namespace {

const char *const kOnLabels[] = {"off", "on"};
// "rise" is from before `measure`: the instrument, with measure level-and-delta whatever the trigger file says.
// It stays at 1 so presets saved with "set env1.source 2" (exp) still mean exp
const char *const kSourceLabels[] = {"level", "rise", "exp"};
const char *const kMeasureLabels[] = {"level", "delta", "level-or-delta", "level-and-delta"};
const char *const kHoldByLabels[] = {"time", "trigger"};
const char *const kRetrigLabels[] = {"always", "when-idle"};
const char *const kCurveLabels[] = {"linear", "fast", "slow", "s-curve"};
const char *const kHoldCurveLabels[] = {"linear", "fast", "slow", "s-curve", "follow-trigger"};
enum { kLinear, kFast, kSlow, kSCurve, kFollowTrigger };

constexpr float kExpHysteresis = 0.05f;

enum {
    kOn, kSource, kMeasure, kLevel, kRearm, kDLevel, kDRearm, kExpLevel, kWindow, kFloor, kReset,
    kHoldBy, kRetrig, kAttack, kACurve, kPeak, kHold, kHoldEnd, kHCurve, kRelease, kRCurve,
};
const ParamDesc kParams[] = {
    {"on",       "On",                  0.0f,    1.0f,    1.0f,   "",   Curve::Stepped, kOnLabels},
    {"source",   "Trigger source",      0.0f,    2.0f,    0.0f,   "",   Curve::Stepped, kSourceLabels},
    {"measure",  "Trigger on",          0.0f,    3.0f,    0.0f,   "",   Curve::Stepped, kMeasureLabels},
    {"level",    "Trigger level",       -80.0f,  0.0f,    -40.0f, "dB", Curve::Linear},
    {"rearm",    "Re-arm",              1.0f,    10.0f,   6.0f,   "dB", Curve::Linear},
    {"dlevel",   "Trigger delta",       1.0f,    80.0f,   6.0f,   "dB", Curve::Linear},
    {"drearm",   "Re-arm delta",        -80.0f,  -1.0f,   -1.0f,  "dB", Curve::Linear},
    {"explevel", "Expression level",    0.0f,    1.0f,    0.5f,   "",   Curve::Linear},
    {"window",   "RMS window",          1.0f,    50.0f,   5.0f,   "ms", Curve::Log},
    {"floor",    "Floor",               -120.0f, -40.0f,  -80.0f, "dB", Curve::Linear},
    {"reset",    "Reset after trigger", 0.0f,    1.0f,    1.0f,   "",   Curve::Stepped, kOnLabels},
    {"holdby",   "Hold lasts",          0.0f,    1.0f,    0.0f,   "",   Curve::Stepped, kHoldByLabels},
    {"retrig",   "Retrigger",           0.0f,    1.0f,    0.0f,   "",   Curve::Stepped, kRetrigLabels},
    {"attack",   "Attack",              0.1f,    2000.0f, 5.0f,   "ms", Curve::Log},
    {"acurve",   "Attack curve",        0.0f,    3.0f,    0.0f,   "",   Curve::Stepped, kCurveLabels},
    {"peak",     "Peak",                0.0f,    1.0f,    1.0f,   "",   Curve::Linear},
    {"hold",     "Hold",                0.0f,    1000.0f, 30.0f,  "ms", Curve::Linear},
    {"holdend",  "Hold end",            0.0f,    1.0f,    1.0f,   "",   Curve::Linear},
    {"hcurve",   "Hold curve",          0.0f,    4.0f,    0.0f,   "",   Curve::Stepped, kHoldCurveLabels},
    {"release",  "Release",             1.0f,    5000.0f, 300.0f, "ms", Curve::Log},
    {"rcurve",   "Release curve",       0.0f,    3.0f,    1.0f,   "",   Curve::Stepped, kCurveLabels},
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
    msLen_ = (size_t) lroundf(sampleRate / 1000.0f);
    if (msLen_ < 1) msLen_ = 1;
    msLeft_ = msLen_;
    stage_ = StageId::Idle;
    value_ = 0.0f;
    armed_ = true;
    triggerOn_ = false;
    levelOn_ = deltaOn_ = false;
    sum_ = 0.0;
    refill_ = 0;
    since_ = Detector::kMaxWindow;  // The detector starts out with silence, which counts
    for (float &h : history_) h = 0.0f;
    rewindow_ = true;
}

void Envelope::Update(const float *p, const Context &)
{
    float ms = sampleRate_ / 1000.0f;
    on_ = lroundf(p[kOn]) == 1;
    long src = lroundf(p[kSource]);
    source_ = src == 2 ? Source::Exp : Source::Level;
    long measure = src == 1 ? 3 : lroundf(p[kMeasure]);
    useLevel_ = measure != 1;
    useDelta_ = measure != 0;
    both_ = measure == 3;
    if (!useLevel_) levelOn_ = false;
    if (!useDelta_) deltaOn_ = false;
    levelPow_ = ToPow(p[kLevel]);
    rearmPow_ = ToPow(p[kLevel] - p[kRearm]);
    deltaRatio_ = ToPow(p[kDLevel]);
    deltaRearmRatio_ = ToPow(p[kDRearm]);
    expLevel_ = p[kExpLevel];
    reset_ = lroundf(p[kReset]) == 1;

    float  floorPow = p[kFloor] <= -119.5f ? 0.0f : ToPow(p[kFloor]);
    size_t window = (size_t) lroundf(p[kWindow] * ms);
    window = window < 1 ? 1 : window > Detector::kMaxWindow ? Detector::kMaxWindow : window;
    deltaMs_ = (window + msLen_ / 2) / msLen_;  // The change over one window, a millisecond at a time
    if (deltaMs_ < 1) deltaMs_ = 1;
    if (deltaMs_ > kHistory - 1) deltaMs_ = kHistory - 1;
    if (window != window_ || floorPow != floorPow_) {
        window_ = window;
        floorPow_ = floorPow;
        rewindow_ = true;  // Worked out in Process, which has the detector
    }

    holdByTrigger_ = lroundf(p[kHoldBy]) == 1;
    whenIdle_ = lroundf(p[kRetrig]) == 1;
    attack_ = p[kAttack] * ms;
    hold_ = p[kHold] * ms;
    release_ = p[kRelease] * ms;
    peak_ = p[kPeak];
    holdEnd_ = p[kHoldEnd];
    aCurve_ = (int) lroundf(p[kACurve]);
    hCurve_ = (int) lroundf(p[kHCurve]);
    rCurve_ = (int) lroundf(p[kRCurve]);
    if (hCurve_ == kFollowTrigger) {  // On at 1 until the trigger goes off, then straight into the release
        holdByTrigger_ = true;
        hold_ = 0.0f;
        peak_ = holdEnd_ = 1.0f;
    }
}

void Envelope::Rewindow(const Detector &detector)
{
    // Only what came after the last reset is in the window; if that's less than the window, the rest refills
    size_t count = since_ < window_ ? since_ : window_;
    refill_ = window_ - count;
    sum_ = 0.0;
    for (size_t n = 1; n <= count; n++) sum_ += Floored(detector.Back(0, n));
    rewindow_ = false;
}

void Envelope::Process(const Detector &detector, float exp, size_t frames)
{
    fired_ = false;
    if (rewindow_) Rewindow(detector);
    const float inv = 1.0f / (float) window_;
    // The expression pedal changes once per block
    const bool expOn = exp >= expLevel_, expOff = exp < expLevel_ - kExpHysteresis;

    for (size_t i = 0; i < frames; i++) {
        // The level: slide the window on one sample. Samples from before a reset aren't in the sum, so they
        // don't leave it
        bool settled = refill_ == 0;
        if (settled) sum_ -= Floored(detector.Back(i, window_));
        else refill_--;
        sum_ += Floored(detector.Back(i, 0));
        if (sum_ < 0.0) sum_ = 0.0;
        float pow = (float) sum_ * inv;
        if (pow > peakPow_) peakPow_ = pow;
        if (since_ < Detector::kMaxWindow) since_++;
        if (--msLeft_ == 0) {
            msLeft_ = msLen_;
            historyAt_ = (historyAt_ + 1) % kHistory;
            history_[historyAt_] = pow;
        }

        if (!on_) continue;

        // The trigger: fire turning on; ready again once it's off. gate false: it has gone off (for the hold).
        // The level and its change each turn on at their line and off under their re-arm line; only once the
        // window has refilled after a reset can they go off (until then it can't tell)
        bool fire, rearm, gate;
        if (source_ == Source::Exp) {
            fire = expOn;
            rearm = expOff;
            gate = !expOff;
        } else {
            if (useLevel_) {
                if (pow >= levelPow_) levelOn_ = true;
                else if (settled && pow < rearmPow_) levelOn_ = false;
            }
            if (useDelta_) {
                float before = history_[(historyAt_ + kHistory - deltaMs_) % kHistory];
                if (pow >= before * deltaRatio_ && pow > 0.0f) deltaOn_ = true;
                else if (settled && pow <= before * deltaRearmRatio_) deltaOn_ = false;
            }
            bool on = !useDelta_ ? levelOn_ : !useLevel_ ? deltaOn_ : both_ ? levelOn_ && deltaOn_ : levelOn_ || deltaOn_;
            fire = on;
            rearm = !on;
            gate = on;
        }
        if (fire) triggerOn_ = true;
        else if (!gate) triggerOn_ = false;
        if (fire) {
            if (armed_ && whenIdle_ && stage_ != StageId::Idle) {
                armed_ = false;  // Busy: this trigger is ignored, not saved for when the envelope ends
            } else if (armed_) {
                armed_ = false;
                fired_ = true;
                from_ = Current();  // Attack from wherever the output is, so a retrigger doesn't click
                stage_ = StageId::Attack;
                t_ = 0.0f;
                if (reset_ && source_ != Source::Exp) {  // Empty the window
                    sum_ = 0.0;
                    refill_ = window_;
                    since_ = 0;
                }
            }
        } else if (rearm) {
            armed_ = true;
        }
        Tick();
    }

    if (!on_) {  // Off: output 0; it starts from idle when turned back on
        stage_ = StageId::Idle;
        armed_ = true;
        triggerOn_ = levelOn_ = deltaOn_ = false;
        value_ = 0.0f;
        return;
    }
    value_ = Current();
}

float Envelope::LevelDb() const
{
    double pow = sum_ / (double) window_;
    return pow > 1e-12 ? 10.0f * log10f((float) pow) : -120.0f;
}

float Envelope::TakePeakPow()
{
    float pow = peakPow_;
    peakPow_ = 0.0f;
    return pow;
}

void Envelope::Tick()
{
    if (stage_ == StageId::Idle) return;
    t_ += 1.0f;
    if (stage_ == StageId::Attack && t_ >= attack_) { stage_ = StageId::Hold; t_ = 0.0f; }
    if (Held()) { t_ = 0.0f; return; }  // The hold doesn't start moving until the trigger goes off
    if (stage_ == StageId::Hold && t_ >= hold_) { stage_ = StageId::Release; t_ = 0.0f; from_ = holdEnd_; }
    if (stage_ == StageId::Release && t_ >= release_) stage_ = StageId::Idle;
}

float Envelope::Current() const
{
    switch (stage_) {
    case StageId::Attack:  return from_ + (peak_ - from_) * Shape(aCurve_, t_ / attack_);
    case StageId::Hold:
        if (Held()) return peak_;
        return hold_ > 0.0f ? peak_ + (holdEnd_ - peak_) * Shape(hCurve_, t_ / hold_) : holdEnd_;
    case StageId::Release: return from_ * (1.0f - Shape(rCurve_, t_ / release_));
    default:               return 0.0f;
    }
}
