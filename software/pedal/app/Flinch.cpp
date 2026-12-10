// Flinch (stutter)
//
// The input is always recorded into history, even while held, so a quick re-press captures what was just
// played. On each press the slice is the last semiquaver before the press, and it repeats straight away.
// Over the next semiquaver it is copied into slice one sample at a time (no burst of work in the audio
// interrupt), together with the semiquaver after the press, so a repeat can run up to two semiquavers long
// (duty 200). Each sample is copied before playback reaches it. Engaging and releasing crossfade between
// the dry input and the stutter over kEdgeSamples.
//
// Every semiquaver a new repeat starts at the beginning of the slice and plays for duty% of a semiquaver.
// - Up to 100: the end of each repeat S-curves down to silence, and just before the next repeat the output
//   S-curves up to that repeat's first sample, so it starts with no jump. When the gap is too short for both
//   (near 100) the two curves overlap; at 100 it is one S-curve from the outgoing audio to the first sample.
// - Above 100: each repeat runs on by (duty - 100)% of a semiquaver and crossfades into the next one.

#include "app/Flinch.h"

#include <cmath>

namespace {

constexpr uint32_t kEdgeSamples = 144;    // 3 ms S-curves at the edges of each repeat for duty <= 100
constexpr uint32_t kSliceMax    = 24000;  // Longest semiquaver in samples (30 BPM, the slowest tap tempo)
constexpr uint32_t kHistorySize = 65536;  // Input history in samples (power of 2, 256 KB). Must hold 2 x kSliceMax

float    history[kHistorySize];
uint32_t writePos = 0;           // Only used in the audio interrupt
float    slice[2 * kSliceMax];   // The frozen slice: the semiquaver before the press, then the one after

volatile bool     held = false;
volatile uint32_t sliceLenSetting = 0;  // One semiquaver in samples, from the tap tempo
volatile uint32_t dutySetting = kFlinchDutyDefault;
volatile float    gainSetting = 1.0f;

// Raised-cosine S-curve: 0 at t = 0, 1 at t = 1, flat at both ends
float SCurve(float t)
{
    return 0.5f - 0.5f * cosf(3.1415927f * t);
}

}  // namespace

void Flinch_SetBpm(float bpm)
{
    // Work in hundredths of a BPM, as tap tempo measures it, so the rounding is exact:
    // a semiquaver is a quarter beat, 48000 * 60 / 4 * 100 / bpmX100 samples, rounded.
    uint32_t bpmX100 = (uint32_t) lroundf(bpm * 100.0f);
    if (bpmX100 == 0) {
        return;
    }
    uint32_t samples = (72000000u + bpmX100 / 2) / bpmX100;
    if (samples > kSliceMax) {
        samples = kSliceMax;
    }
    sliceLenSetting = samples;
}

void Flinch_SetHeld(bool h)
{
    held = h;
}

void Flinch_SetDuty(uint32_t duty)
{
    // Below 100, keep the average power the same as duty 100: power scales with duty, so
    // gain = sqrt(100 / duty) (+10 dB at 10). Above 100 the equal-power crossfade already keeps the level.
    gainSetting = duty < 100 ? sqrtf(100.0f / (float) duty) : 1.0f;
    dutySetting = duty;
}

uint32_t Flinch_SliceLen() { return sliceLenSetting; }
uint32_t Flinch_Duty()     { return dutySetting; }
float    Flinch_Gain()     { return gainSetting; }

float Flinch_Process(float in)
{
    static bool wasHeld = false;
    static bool frozen = false;       // Stutter playing (including the release crossfade)
    static bool repeated = false;     // At least one repeat has finished, so a previous one can still be running on
    static uint32_t captureStart = 0; // History position of the slice start (one semiquaver before the press)
    static uint32_t sliceLen = 0;     // Semiquaver length latched at the press
    static uint32_t filled = 0;       // Samples since the press copied into slice (up to sliceLen)
    static uint32_t pos = 0;          // Position in the current repeat
    static uint32_t mixPos = 0;       // Dry/stutter crossfade: 0 = dry, kEdgeSamples = all stutter

    bool isHeld = held;
    if (isHeld && !wasHeld) {  // Every press captures a new slice, even during the release crossfade
        frozen = true;
        sliceLen = sliceLenSetting;
        captureStart = writePos - sliceLen;
        filled = 0;
        pos = 0;
        repeated = false;
    }
    wasHeld = isHeld;
    if (isHeld) {
        if (mixPos < kEdgeSamples) mixPos++;
    } else if (mixPos > 0) {
        mixPos--;
    } else {
        frozen = false;
    }

    history[writePos & (kHistorySize - 1)] = in;
    writePos++;

    if (frozen && filled < sliceLen) {
        slice[filled] = history[(captureStart + filled) & (kHistorySize - 1)];  // Before the press
        slice[sliceLen + filled] = in;  // After the press, for repeats running on past a semiquaver
        filled++;
    }

    if (!frozen) {
        return in;
    }

    uint32_t duty = dutySetting;  // Read every sample so UART changes apply straight away
    float out = 0.0f;
    if (duty <= 100) {
        uint32_t playLen = sliceLen * duty / 100;
        uint32_t fadeLen = playLen / 2 < kEdgeSamples ? playLen / 2 : kEdgeSamples;
        uint32_t approachLen = kEdgeSamples;  // A semiquaver is always far longer than this
        if (pos < playLen) {
            float gain = 1.0f;
            if (pos + fadeLen >= playLen) {  // Fade-out: reaches 0 on the last played sample
                gain = 1.0f - SCurve((float) (pos + fadeLen + 1 - playLen) / (float) fadeLen);
            }
            out = slice[pos] * gain;
        }
        if (pos + approachLen >= sliceLen) {  // Approach: reaches the first sample on the last sample of the period
            float first = slice[0];
            out += first * SCurve((float) (pos + approachLen + 1 - sliceLen) / (float) approachLen);
        }
    } else {
        float current = slice[pos];
        uint32_t fadeLen = sliceLen * (duty - 100) / 100;
        if (repeated && pos < fadeLen) {
            // Equal-power crossfade (sin/cos) from the previous repeat's run-on into this repeat.
            // The two are unrelated audio, so their powers add and the level stays constant.
            float x = ((float) pos + 0.5f) / (float) fadeLen * 1.5707963f;
            float previous = slice[sliceLen + pos];
            out = current * sinf(x) + previous * cosf(x);
        } else {
            out = current;  // The first repeat has nothing to fade in from; the engage crossfade covers its start
        }
    }
    if (++pos >= sliceLen) {
        pos = 0;
        repeated = true;
    }
    out *= gainSetting;

    if (mixPos < kEdgeSamples) {
        float mix = SCurve((float) mixPos / (float) kEdgeSamples);
        out = in * (1.0f - mix) + out * mix;
    }
    return out;
}
