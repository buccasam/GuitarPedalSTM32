// Bass Synth: turns a bass into a synth bass (a saw or a square at the note played, or an octave or two down) that
// seems to start the moment the string is plucked.
//
// Name: Bass Synth
// Groups: Pitch, Sources
//
// A note's pitch can't be known before about a period of it has been heard (24 ms for the low E), so a tracking
// synth starts late. This one covers the gap: the moment a pluck is heard it plays a start sound that needs no
// pitch tracking, and morphs into the synth once the pitch is known (lib/pitch/BassTracker.h, ~20-30 ms):
//
//   square  the bass itself, low-passed and squared off by a comparator (with hysteresis): a square wave at the
//           note's pitch with no delay at all. Octaves down come from flip-flops dividing it, as in analog octave
//           pedals. The synth wave starts in step with it, so the morph doesn't cancel
//   fuzz    the bass clipped hard: a fuzz bass attack
//   dry     the bass as it is
//   ramp    the square for one period, then a saw reset at each of the square's rises, at the speed of the last
//           period measured: a saw at the note's pitch from its second period, before the tracker is sure
//   none    nothing: the synth starts when the pitch is known (a plain tracking synth, for comparison)
//
// The synth follows the bass's own level (a fast envelope follower), and the tracked pitch with its bends and
// vibrato. A new pluck goes back to the start sound until the new note is known. When the tracker loses the note
// without a new pluck (a long decay), the synth keeps the last note.
//
// Parameters:
//   wave    saw, square
//   octave  -2, -1, 0, +1 (the start sound is at the octave too, except fuzz and dry at +1)
//   start   none, square, fuzz, dry, ramp
//   morph   1..200 ms     How long the start sound takes to become the synth, once the pitch is known
//   sub     0..1          A square an octave below the synth (from the start: a flip-flop on the square's rises)
//   glide   0..300 ms     From one note to the next
//   tone    100..12000 Hz The synth's low-pass (12 dB/oct)
//   level   -24..+12 dB
//   dry     0..1          The bass under it
#pragma once

#include "lib/Module.h"
#include "lib/dsp/Biquad.h"
#include "lib/dsp/DbGain.h"
#include "lib/pitch/BassTracker.h"

class BassSynth : public Effect {
public:
    using Effect::Effect;

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    float Comparator(float x);
    float StartSound(float x, float sq);
    float Osc();
    float SubOsc();

    BassTracker tracker_;
    float sampleRate_ = 48000.0f;

    // Settings
    int   wave_ = 0, octave_ = 0, start_ = 1;
    float morphStep_ = 0.001f, glideCoef_ = 0.0f, level_ = 1.0f, dry_ = 0.0f, sub_ = 0.0f;
    DbGain levelDb_;
    Biquad tone_;
    float toneHz_ = -1.0f;

    // Level: the bass's envelope
    float env_ = 0.0f, envAttack_ = 0.0f, envRelease_ = 0.0f, holdLeft_ = 0.0f;

    // Comparator: the low-passed bass, its own envelope, the square, and its dividers
    Biquad compLp_[2];
    float compCut_ = -1.0f;
    float compEnv_ = 0.0f, compRelease_ = 0.0f;
    float square_ = 1.0f;          // The comparator's state, +-1
    float div2_ = 1.0f, div4_ = 1.0f;
    bool  rose_ = false;           // The square rose at this sample (in the start sound's octave)

    // Synth
    bool  playing_ = false;        // Has a note to play (the tracker's, or the last one since no new pluck)
    float sinceRise_ = 0.0f;       // Samples since the square last rose: where it is in its cycle
    bool  risen_ = false;          // It has risen since the last pluck
    float rampPhase_ = 0.0f, rampInc_ = 0.0f;  // Start "ramp": a saw reset at each rise, at the last period's speed
    float pending_ = 0.0f;         // A period that disagreed with the last: taken if the next one agrees with it
    float morph_ = 0.0f;           // 0 = start sound, 1 = synth
    float midi_ = -1.0f;           // The note the oscillator plays (with glide), before the octave
    float phase_ = 0.0f, inc_ = 0.0f;
    float subPhase_ = 0.0f, subSign_ = 1.0f;  // The sub: its phase, and the flip-flop it starts from
};
