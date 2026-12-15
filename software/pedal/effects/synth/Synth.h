// Synth: plays the notes the guitar plays, from the chain's pitch detector (CHAIN_PITCH, the chain editor's
// Pitch). A source, like an oscillator: mix it with the guitar (or anything) through a Mixer.
//
// Name: Synth
// Groups: Sources, Pitch
//
// One note or chords comes from the chain's pitch settings, so it is fixed when the chain is built: with one
// note (mode=mono) it has one voice, following the detected note's exact pitch (bends and vibrato too); with
// chords (mode=poly) a voice per note, as many as the detector's maxnotes. Only those voices run.
//
// Each voice's level is the note's strength from the detector (mono: how clearly it repeats; chords: its score
// against the strongest note), times gain. Its envelope is either the synth's own (attack when the note starts,
// full while it's detected, then hold and release after it goes) or one of the chain's input envelopes (env1..),
// shaped in the Envelope tab from the guitar's level: then attack, hold and release aren't used.
//
// Waves are band-limited where it matters (PolyBLEP saw and square) so high notes don't alias.
//
// Parameters:
//   wave     sine, triangle, square, saw-up, saw-down
//   octave   -2..+2 octaves from the note played
//   gain     -24..+12 dB
//   env      own, env1..env4 (the chain's input envelopes)
//   attack   1..2000 ms     (own envelope)
//   hold     0..2000 ms     sounding on after the detector loses the note (own envelope)
//   release  1..5000 ms     (own envelope)
//
// CPU: about 60 cycles a sample per sounding voice (~1.5% of the STM32H7B0 each, all six ~9%); the chain
// editor counts the voices the chain's pitch
// settings allow. RAM: under 300 bytes.
#pragma once

#include "lib/Module.h"
#include "lib/dsp/DbGain.h"
#include "lib/pitch/PitchDetector.h"

class Synth : public Source {
public:
    using Source::Source;

    static constexpr int kMaxVoices = PitchDetector::kMaxNotes;

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;
    void Process(float *out, size_t frames) override;
    bool BenchRun(float *buf, size_t frames) override;  // Every voice sounding: the worst case

private:
    enum class Stage : uint8_t { Off, Attack, Sustain, Hold, Release };
    struct Voice {
        int   note = -1;      // The detected note (whole MIDI number) this voice plays; -1 none
        bool  held = false;   // The detector still reports it
        Stage stage = Stage::Off;
        float env = 0.0f;     // Own envelope, 0..1
        float holdLeft = 0.0f;  // Samples
        float phase = 0.0f;   // 0..1
        float inc = 0.0f;     // Phase per sample
        float amp = 0.0f;     // Level at the end of the last block (strength x gain)
        float ampTarget = 0.0f;
        float midi = -1000.0f;  // The pitch inc is for (with the octave), so it's only worked out on a change
        bool  fast = false;     // Releasing quickly: the detector replaced its note (input envelope)
    };

    void  Follow(const PitchFollow &pf);
    void  NoteOn(Voice &v, int note, float midi, float strength);
    void  SetPitch(Voice &v, float midi);
    float Wave(float phase, float inc) const;

    Voice voices_[kMaxVoices];
    int   count_ = 1;          // Voices this chain's pitch settings allow
    float sampleRate_ = 48000.0f;
    int   wave_ = 0;
    int   octave_ = 0;
    float gain_ = 1.0f;
    DbGain gainDb_;
    int   envSource_ = 0;      // 0 own, 1..4 env1..env4
    float attackStep_ = 0.01f, releaseStep_ = 0.001f, holdSamples_ = 0.0f;
    float extEnv_ = 0.0f, extEnvTarget_ = 0.0f;  // The input envelope's value (env1..), ramped over each block
    float voiceScale_ = 0.5f;  // Per voice, so a full chord doesn't clip
    bool  bench_ = false;
};
