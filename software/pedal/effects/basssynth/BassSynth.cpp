#include "effects/basssynth/BassSynth.h"

#include <cmath>

namespace {

const char *const kWaveLabels[] = {"saw", "square"};
const char *const kOctaveLabels[] = {"-2", "-1", "0", "+1"};
const char *const kStartLabels[] = {"none", "square", "fuzz", "dry", "ramp"};

enum { kWave, kOctave, kStart, kMorph, kSub, kGlide, kTone, kLevel, kDry };
const ParamDesc kParams[] = {
    {"wave",   "Wave",       0.0f,   1.0f,     0.0f,    "",   Curve::Stepped, kWaveLabels},
    {"octave", "Octave",     -2.0f,  1.0f,     0.0f,    "",   Curve::Stepped, kOctaveLabels},
    {"start",  "Start",      0.0f,   4.0f,     4.0f,    "",   Curve::Stepped, kStartLabels},
    {"morph",  "Morph",      1.0f,   200.0f,   10.0f,   "ms", Curve::Log},
    {"sub",    "Sub",        0.0f,   1.0f,     0.0f,    "",   Curve::Linear},
    {"glide",  "Glide",      0.0f,   300.0f,   0.0f,    "ms", Curve::Linear},
    {"tone",   "Tone",       100.0f, 12000.0f, 6000.0f, "Hz", Curve::Log},
    {"level",  "Level",      -24.0f, 12.0f,    0.0f,    "dB", Curve::Linear},
    {"dry",    "Dry",        0.0f,   1.0f,     0.0f,    "",   Curve::Linear},
};

constexpr float kSquareLevel = 0.6f;    // A square is louder than a saw of the same peak: match them
constexpr float kHysteresis = 0.35f;    // The comparator flips at this share of the low-passed bass's peak
constexpr float kMorphDownMs = 2.0f;    // Back to the start sound at a pluck: quick, but no click

// PolyBLEP: the step correction around a saw or square's jump, so it doesn't alias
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

inline float Hz(float midi) { return 440.0f * exp2f((midi - 69.0f) / 12.0f); }

}  // namespace

PEDAL_COLD const ParamDesc *BassSynth::Params(size_t &count) const
{
    count = sizeof(kParams) / sizeof(kParams[0]);
    return kParams;
}

PEDAL_COLD void BassSynth::Init(float sampleRate)
{
    sampleRate_ = sampleRate;
    BassTrackerConfig cfg;
    cfg.onsetDb = 6.0f;
    tracker_.Init(sampleRate, cfg);
    env_ = compEnv_ = holdLeft_ = 0.0f;
    envAttack_ = 1.0f - expf(-1.0f / (0.0005f * sampleRate));
    envRelease_ = expf(-1.0f / (0.06f * sampleRate));
    compRelease_ = expf(-1.0f / (0.04f * sampleRate));
    square_ = div2_ = div4_ = 1.0f;
    rose_ = false;
    playing_ = false;
    sinceRise_ = rampPhase_ = rampInc_ = pending_ = subPhase_ = 0.0f;
    subSign_ = 1.0f;
    risen_ = false;
    morph_ = 0.0f;
    midi_ = -1.0f;
    phase_ = inc_ = 0.0f;
    compCut_ = toneHz_ = -1.0f;
    for (Biquad &b : compLp_) b.Reset();
    tone_.Reset();
}

PEDAL_COLD void BassSynth::Update(const float *p, const Context &)
{
    wave_ = (int) lroundf(p[kWave]);
    octave_ = (int) lroundf(p[kOctave]);
    start_ = (int) lroundf(p[kStart]);
    morphStep_ = 1.0f / (0.001f * p[kMorph] * sampleRate_);
    sub_ = p[kSub];
    glideCoef_ = p[kGlide] > 0.5f ? expf(-1.0f / (0.001f * p[kGlide] * sampleRate_)) : 0.0f;
    level_ = levelDb_(p[kLevel]);
    dry_ = p[kDry];
    if (p[kTone] != toneHz_) {
        toneHz_ = p[kTone];
        tone_.Set(FilterType::Lowpass, toneHz_, 0.707f, sampleRate_);
    }
    // The comparator's low-pass: above the note's fundamental, below its 2nd harmonic when the note is known; before
    // that, open enough for most notes (lower is cleaner, but late: a steep low-pass delays what it lets through)
    float note = playing_ ? midi_ : -1.0f;
    float cut = note >= 0.0f ? 1.5f * Hz(note) : 250.0f;
    cut = cut < 60.0f ? 60.0f : cut > 600.0f ? 600.0f : cut;
    if (fabsf(cut - compCut_) > 0.02f * cut) {
        compCut_ = cut;
        for (Biquad &b : compLp_) b.Set(FilterType::Lowpass, cut, 0.707f, sampleRate_);
    }
}

// The square at the note's pitch, with no delay: a comparator with hysteresis on the low-passed bass
float BassSynth::Comparator(float x)
{
    float y = compLp_[1].Process(compLp_[0].Process(x));
    float a = fabsf(y);
    compEnv_ = a > compEnv_ ? a : compEnv_ * compRelease_;
    float h = kHysteresis * compEnv_;
    rose_ = false;
    if (square_ < 0.0f && y > h) {
        square_ = 1.0f;
        div2_ = -div2_;
        if (div2_ > 0.0f) div4_ = -div4_;
        rose_ = octave_ == 0 || octave_ == 1 || (octave_ == -1 && div2_ > 0.0f) || (octave_ == -2 && div2_ > 0.0f && div4_ > 0.0f);
    } else if (square_ > 0.0f && y < -h) {
        square_ = -1.0f;
    }
    switch (octave_) {
    case -2: return div4_;
    case -1: return div2_;
    case 1:  return a > 0.5f * compEnv_ ? 1.0f : -1.0f;  // Full-wave: twice per period
    default: return square_;
    }
}

float BassSynth::StartSound(float x, float sq)
{
    switch (start_) {
    case 1: return kSquareLevel * sq;
    case 2: {
        float v = 4.0f * x / (env_ + 1e-6f);
        return 0.8f * v / (1.0f + fabsf(v));
    }
    case 3: return x / (env_ + 1e-6f);
    case 4: {
        if (rampInc_ <= 0.0f) return kSquareLevel * sq;  // No period measured since the pluck yet
        float v = 1.0f - 2.0f * rampPhase_ + Blep(rampPhase_, rampInc_);
        return v;
    }
    default: return 0.0f;
    }
}

float BassSynth::Osc()
{
    float t = phase_, dt = inc_;
    float v;
    if (wave_ == 1) {
        float s = t < 0.5f ? 1.0f : -1.0f;
        float t2 = t + 0.5f;
        if (t2 >= 1.0f) t2 -= 1.0f;
        v = kSquareLevel * (s + Blep(t, dt) - Blep(t2, dt));
    } else {
        v = 1.0f - 2.0f * t + Blep(t, dt);  // Falling saw: its fundamental is in phase with the square's
    }
    phase_ += inc_;
    if (phase_ >= 1.0f) phase_ -= 1.0f;
    return v;
}

// A square an octave below the synth, in step with it
float BassSynth::SubOsc()
{
    const float dt = 0.5f * inc_;
    float t = subPhase_;
    float t2 = t + 0.5f;
    if (t2 >= 1.0f) t2 -= 1.0f;
    const float v = kSquareLevel * ((t < 0.5f ? 1.0f : -1.0f) + Blep(t, dt) - Blep(t2, dt));
    subPhase_ += dt;
    if (subPhase_ >= 1.0f) subPhase_ -= 1.0f;
    return v;
}

void BassSynth::Process(float *buf, size_t frames)
{
    const float downStep = 1.0f / (0.001f * kMorphDownMs * sampleRate_);
    for (size_t i = 0; i < frames; i++) {
        const float x = buf[i];
        tracker_.Push(x);
        if (tracker_.Onset()) {
            playing_ = false;
            risen_ = false;     // Periods from before the pluck don't count
            rampInc_ = 0.0f;
            compEnv_ *= 0.25f;  // Thresholds from the last note's level would hold the square still
        }
        const float note = tracker_.Midi();
        if (note >= 0.0f) {
            if (!playing_) {
                playing_ = true;
                midi_ = note;
                // Start the wave where the square is in its cycle, so the morph doesn't cancel
                inc_ = fminf(Hz(midi_ + 12.0f * (float) octave_) / sampleRate_, 0.45f);
                phase_ = sinceRise_ * inc_;
                phase_ -= floorf(phase_);
                subPhase_ = 0.5f * phase_ + (subSign_ > 0.0f ? 0.0f : 0.5f);
            } else {
                midi_ = glideCoef_ > 0.0f ? note + glideCoef_ * (midi_ - note) : note;
            }
        }
        // Level: peak follower, quick up; each peak held a little over a period (so a low note's level doesn't
        // ripple at its own pitch), then down slowly
        const float ax = fabsf(x);
        if (ax > env_) {
            env_ += envAttack_ * (ax - env_);
            holdLeft_ = playing_ ? 1.25f / inc_ * exp2f((float) octave_) : 0.03f * sampleRate_;
        } else if (holdLeft_ > 0.0f) {
            holdLeft_ -= 1.0f;
        } else {
            env_ *= envRelease_;
        }

        const float sq = Comparator(x);
        if (rose_) {
            // A period, measured from rise to rise: the ramp's speed, if it's a plausible note
            const float lo = sampleRate_ / (1000.0f * exp2f((float) octave_)), hi = sampleRate_ / (25.0f * exp2f((float) octave_));
            const float period = sinceRise_ + 1.0f;
            subSign_ = -subSign_;  // The sub: a flip-flop on the square's rises
            if (risen_ && period >= lo && period <= hi) {
                // A stray rise (a harmonic crossing during the attack) gives one odd period: take a new period
                // when it agrees with the last one, or when the same new one comes twice
                const float last = rampInc_ > 0.0f ? 1.0f / rampInc_ : 0.0f;
                if (last <= 0.0f || fabsf(period - last) < 0.2f * last || fabsf(period - pending_) < 0.2f * period) {
                    rampInc_ = 1.0f / period;
                    pending_ = 0.0f;
                } else {
                    pending_ = period;
                }
            }
            risen_ = true;
            rampPhase_ = 0.0f;
            sinceRise_ = 0.0f;
        } else {
            sinceRise_ += 1.0f;
            rampPhase_ += rampInc_;
            if (rampPhase_ > 1.0f) rampPhase_ = 1.0f;  // Late rise (the note falling): wait at the bottom
        }
        if (playing_) inc_ = fminf(Hz(midi_ + 12.0f * (float) octave_) / sampleRate_, 0.45f);

        if (playing_) {
            morph_ += morphStep_;
            if (morph_ > 1.0f) morph_ = 1.0f;
        } else {
            morph_ -= downStep;
            if (morph_ < 0.0f) morph_ = 0.0f;
        }
        float v = 0.0f;
        if (morph_ < 1.0f) v += (1.0f - morph_) * (StartSound(x, sq) + (start_ == 0 ? 0.0f : sub_ * kSquareLevel * subSign_));
        if (morph_ > 0.0f) v += morph_ * (Osc() + sub_ * SubOsc());
        else if (playing_) Osc(), SubOsc();  // Keep the phases turning
        buf[i] = tone_.Process(v * env_ * level_) + dry_ * x;
    }
}
