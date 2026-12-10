// How it works
//
// The input is always recorded into history_, even while held, so a quick re-press captures what was
// just played. On each press the slice is the last division before the press, and it repeats straight
// away. Over the next division it is copied into slice_ one sample at a time (no burst of work in the
// audio interrupt), together with the division after the press, so a repeat can run up to two divisions
// long (duty 200). Each sample is copied before playback reaches it. Engaging and releasing crossfade
// between the dry input and the stutter over edge_ samples.
//
// Every division a new repeat starts at the beginning of the slice and plays for duty% of a division.
// - Up to 100: the end of each repeat S-curves down to silence, and just before the next repeat the output
//   S-curves up to that repeat's first sample, so it starts with no jump. When the gap is too short for both
//   (near 100) the two curves overlap; at 100 it is one S-curve from the outgoing audio to the first sample.
// - Above 100: each repeat runs on by (duty - 100)% of a division and crossfades into the next one.

#include "effects/flinch/Flinch.h"

#include <cmath>

namespace {

const char *const kDivLabels[] = {"1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32"};
const double kDivBeats[] = {1.0, 1.0 / 2, 1.0 / 3, 1.0 / 4, 1.0 / 6, 1.0 / 8};

enum { kHold, kDuty, kDiv, kEdge };
const ParamDesc kParams[] = {
    {"hold", "Hold",     0.0f,  1.0f,   0.0f,   "",   Curve::Stepped},
    {"duty", "Duty",     10.0f, 200.0f, 100.0f, "%",  Curve::Stepped},
    {"div",  "Division", 0.0f,  5.0f,   3.0f,   "",   Curve::Stepped, kDivLabels},
    {"edge", "Edge",     0.5f,  10.0f,  3.0f,   "ms", Curve::Log},
};

// Raised-cosine S-curve: 0 at t = 0, 1 at t = 1, flat at both ends
float SCurve(float t)
{
    return 0.5f - 0.5f * cosf(3.1415927f * t);
}

}  // namespace

const ParamDesc *Flinch::Params(size_t &count) const
{
    count = sizeof(kParams) / sizeof(kParams[0]);
    return kParams;
}

void Flinch::Init(float sampleRate)
{
    sampleRate_ = sampleRate;
    uint32_t cap = (uint32_t) (0.5f * sampleRate);
    sliceCap_ = cap < kSliceMax ? cap : kSliceMax;
}

void Flinch::SetDuty(uint32_t duty)
{
    // Below 100, keep the average power the same as duty 100: power scales with duty, so
    // gain = sqrt(100 / duty) (+10 dB at 10). Above 100 the equal-power crossfade already keeps the level.
    gain_ = duty < 100 ? sqrtf(100.0f / (float) duty) : 1.0f;
    duty_ = duty;
}

void Flinch::Update(const float *p, const Context &ctx)
{
    held_ = p[kHold] >= 0.5f;

    uint32_t duty = (uint32_t) lroundf(p[kDuty]);
    if (duty != duty_) {
        SetDuty(duty);
    }

    int div = (int) lroundf(p[kDiv]);
    if (ctx.bpm != lastBpm_ || div != lastDiv_) {
        lastBpm_ = ctx.bpm;
        lastDiv_ = div;
        // Work in hundredths of a BPM, as tap tempo measures it, so 1/16 at 48 kHz rounds exactly as the
        // original integer formula did: sampleRate * 60 * 100 * beats / bpmX100, rounded
        double bpmX100 = (double) lroundf(ctx.bpm * 100.0f);
        double samples = floor((double) sampleRate_ * 6000.0 * kDivBeats[div] / bpmX100 + 0.5);
        sliceLenSetting_ = samples > sliceCap_ ? sliceCap_ : (uint32_t) samples;  // Takes effect on the next press
    }

    uint32_t edge = (uint32_t) lroundf(p[kEdge] * sampleRate_ / 1000.0f);
    edge_ = edge > 0 ? edge : 1;
    if (mixPos_ > edge_) {
        mixPos_ = edge_;
    }
}

void Flinch::Process(float *buf, size_t frames)
{
    for (size_t i = 0; i < frames; i++) {
        buf[i] = ProcessSample(buf[i]);
    }
}

float Flinch::ProcessSample(float in)
{
    if (held_ && !wasHeld_) {  // Every press captures a new slice, even during the release crossfade
        frozen_ = true;
        sliceLen_ = sliceLenSetting_;
        captureStart_ = writePos_ - sliceLen_;
        filled_ = 0;
        pos_ = 0;
        repeated_ = false;
    }
    wasHeld_ = held_;
    if (held_) {
        if (mixPos_ < edge_) mixPos_++;
    } else if (mixPos_ > 0) {
        mixPos_--;
    } else {
        frozen_ = false;
    }

    history_[writePos_ & (kHistorySize - 1)] = in;
    writePos_++;

    if (frozen_ && filled_ < sliceLen_) {
        slice_[filled_] = history_[(captureStart_ + filled_) & (kHistorySize - 1)];  // Before the press
        slice_[sliceLen_ + filled_] = in;  // After the press, for repeats running on past a division
        filled_++;
    }

    if (!frozen_) {
        return in;
    }

    float out = 0.0f;
    if (duty_ <= 100) {
        uint32_t playLen = sliceLen_ * duty_ / 100;
        uint32_t fadeLen = playLen / 2 < edge_ ? playLen / 2 : edge_;
        uint32_t approachLen = edge_ < sliceLen_ / 2 ? edge_ : sliceLen_ / 2;
        if (pos_ < playLen) {
            float gain = 1.0f;
            if (pos_ + fadeLen >= playLen) {  // Fade-out: reaches 0 on the last played sample
                gain = 1.0f - SCurve((float) (pos_ + fadeLen + 1 - playLen) / (float) fadeLen);
            }
            out = slice_[pos_] * gain;
        }
        if (pos_ + approachLen >= sliceLen_) {  // Approach: reaches the first sample on the last sample of the period
            out += slice_[0] * SCurve((float) (pos_ + approachLen + 1 - sliceLen_) / (float) approachLen);
        }
    } else {
        float current = slice_[pos_];
        uint32_t fadeLen = sliceLen_ * (duty_ - 100) / 100;
        if (repeated_ && pos_ < fadeLen) {
            // Equal-power crossfade (sin/cos) from the previous repeat's run-on into this repeat.
            // The two are unrelated audio, so their powers add and the level stays constant.
            float x = ((float) pos_ + 0.5f) / (float) fadeLen * 1.5707963f;
            float previous = slice_[sliceLen_ + pos_];
            out = current * sinf(x) + previous * cosf(x);
        } else {
            out = current;  // The first repeat has nothing to fade in from; the engage crossfade covers its start
        }
    }
    if (++pos_ >= sliceLen_) {
        pos_ = 0;
        repeated_ = true;
    }
    out *= gain_;

    if (mixPos_ < edge_) {
        float mix = SCurve((float) mixPos_ / (float) edge_);
        out = in * (1.0f - mix) + out * mix;
    }
    return out;
}
