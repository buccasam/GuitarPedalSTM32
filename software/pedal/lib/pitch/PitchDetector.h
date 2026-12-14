// PitchDetector: finds the notes being played, a frame at a time, for effects to follow (the Synth, through
// app/ChainPitch.h). Fed one input sample at a time, like the rest of the pedal's audio.
//
// The input is low-passed and decimated to the analysis rate first (12 kHz is plenty: the highest note,
// E6 at 1319 Hz, is far below 6 kHz, and every step costs a quarter of what it would at 48 kHz). Every hop
// it analyses the latest window:
//
// Mono, one note:
//   YIN (de Cheveigne & Kawahara, 2002): the cumulative mean normalized difference between the window and
//     itself shifted by each period; a dip means "repeats at this period". Clarity = 1 - dip depth.
//   Autocorrelation: the McLeod pitch method's normalized square difference (McLeod & Wyvill, 2005),
//     autocorrelation scaled so a perfect repeat scores 1. Clarity = the peak's height.
//   Every dip/peak with clarity >= threshold is a candidate. A period's multiples (2T, 3T) repeat too, so
//   candidates at multiples of each other are one family, represented by its shortest period that's nearly
//   as clear as the family's best (which also stops a strong 2nd harmonic reading as an octave up).
//   Families left: pick the lowest note, or the strongest.
//   With several notes sounding, both find the period they share (C3 and G3 repeat together every C2 period),
//   which isn't a note played. So:
//   Peak (algo=peak): an FFT of the same window (Hann, zero-padded to twice its length); its peaks within
//     peakdb of the strongest are notes' fundamentals or harmonics. Lowest: the lowest such peak (a guitar's
//     lowest note always has its fundamental). Strongest: the strongest peak, or the lower peak it's a harmonic
//     of. Then YIN's difference function, searched only within 3% of that period, gives the exact pitch.
//
// Poly, several notes (YIN and autocorrelation only ever find one period, so poly has its own method):
//   Harmonic summation (Klapuri, 2006): an FFT of the window; each note in range scores the weighted sum of
//   the spectrum at its harmonics. The best note is taken, its harmonics are taken out of the spectrum
//   (only as much as its neighbouring harmonics suggest, so a harmonic shared with another note survives),
//   and it repeats until the next best scores under poly threshold x the first, or max notes. The main note
//   is the lowest or the strongest. Details that matter: the spectrum is whitened first (so loud low
//   harmonics don't outweigh the rest); harmonics are matched to the spectrum's interpolated peaks within
//   25 cents (bins are too coarse for low notes, and half a semitone lets a low note's flat 7th harmonic
//   pass as a note); and a note an octave below the winner that scores nearly as well wins instead.
//   Octave doublings (C3 and C4 together) are often reported as one note: they don't change the chord.
//
// Below the gate level nothing is detected. Then, so a note doesn't flicker, it only shows once it's been
// found in `steady` frames in a row, and goes once it's been missing for as many (Held()).
#pragma once

#include <cstddef>

#include "lib/dsp/Biquad.h"
#include "lib/dsp/Fft.h"

struct PitchConfig {
    bool  poly = false;          // false: one note (YIN or autocorrelation); true: harmonic summation
    int   monoAlgo = 2;          // Mono: 0 YIN, 1 autocorrelation (McLeod), 2 lowest spectral peak + YIN refinement
    int   rate = 12000;          // Analysis sample rate (Hz): the input is decimated to about this
    int   lowNote = 23;          // Lowest note expected, MIDI: 23 = B0 (30.9 Hz), a 5-string bass's low B
    int   highNote = 88;         // Highest, MIDI: 88 = E6 (1319 Hz), the high E string's 24th fret
    float threshold = 0.85f;     // Mono, YIN and autocorrelation: clarity a period needs, 0..1
    float peakDb = 15.0f;        // Mono, peak: a spectral peak within this many dB of the strongest is a note
    float monoWindowMs = 50.0f;  // Mono: the window, at least two periods of the lowest note (0: just that)
    float onsetDb = 9.0f;        // Mono, peak: a jump this big in the level (over 2 ms, against the loudest 2 ms of the 6-20 ms before) is
                                 // a picked note's attack: until a whole window has passed, only what came since
                                 // is analysed, once it holds two periods of the note (0: off, the whole window)
    float skew = 0.5f;           // Mono, peak: where the window peaks, 0.5 = the middle (Hann); higher favours the newest
                                 // samples, so a new note (a slur, a hammer-on, no attack) takes over sooner
    float minClarity = 0.0f;     // Mono, peak: how clearly the note must repeat (YIN, 0..1) to be reported
    bool  strongest = false;     // Which note leads when several pass: the lowest, or the strongest
    float gateDb = -50.0f;       // Window level (RMS, dBFS) below which nothing is detected
    float hopMs = 10.0f;         // How often it analyses
    int   steady = 2;            // Frames in a row a note must be found (or missed) to show (or go)
    int   maxNotes = 6;          // Poly: most notes at once
    float polyThreshold = 0.3f;  // Poly: score a note needs, relative to the first (strongest) one
    float windowMs = 170.0f;     // Poly: FFT window (rounded to a power of two of samples)
    float tuneCents = 0.0f;      // Poly: the instrument's tuning against A440, cents (where auto tuning starts)
    bool  autoTune = true;       // Poly: follow the instrument's tuning, from the notes found
    float inharm = 1e-4f;       // Poly: string stiffness B: harmonic h is at h f0 sqrt(1 + B h^2)
    int   octaves = 1;           // Poly: a note an octave above another found: 0 dropped (taken for its 2nd
                                 // harmonic), 1 kept, 2 kept if the lower note's even harmonics are strong enough
    float octaveRatio = 1.5f;    // Poly, octaves=2: even harmonics this much stronger than the odd ones around them
    float fundamental = 0.2f;    // Poly: a note's fundamental must be at least this share of its strongest of
                                 // harmonics 1-4 (0: no check). Stops a chord reading as the note its notes are
                                 // harmonics of (C3 G3 C4 E4 G4 are C2's 2nd to 6th), which isn't played

    // One setting by name, as the render tool's --pitch and a console command would give it:
    // mode mono|poly, algo yin|acf|peak, peakdb, mwin, onset, skew, minclarity, rate, low, high, thresh, pick lowest|strongest, gate, hop, steady,
    // maxnotes, polythresh, window, tune, autotune, inharm, octaves, octratio, fund. False if the name or value isn't known.
    bool Set(const char *key, const char *value);
};

// On the pedal: it's big (about 230 KB of buffers) and has non-zero defaults, so don't make a plain static or
// global one: the whole object would be copied from flash at start-up. Construct it at run time in zeroed RAM
// (placement new into a static byte array, as app/Bench.cpp does).
class PitchDetector {
public:
    static constexpr int    kMaxNotes = 6;
    static constexpr size_t kMaxBuf = Fft::kMax;  // Analysis samples kept: enough for B0 at 48 kHz

    struct Note {
        float midi;      // Fractional: 69.1 is A4 10 cents sharp. Poly notes are whole semitones
        float strength;  // Mono: clarity, 0..1. Poly: score relative to the strongest note, 0..1
    };
    struct Frame {
        int   count = 0;
        Note  notes[kMaxNotes] = {};  // Lowest first
        int   main = -1;              // Index of the leading note, -1 if none
        float levelDb = -120.0f;      // The window's level
    };

    void Init(float inputRate, const PitchConfig &config);

    // One input sample. True when it completed a frame: read it with Raw() and Held()
    bool Push(float x);

    const Frame &Raw() const { return raw_; }    // What this frame found
    const Frame &Held() const { return held_; }  // After the steady filter: what to show or follow

    float Rate() const { return aRate_; }                      // Analysis rate, Hz
    float TuneCents() const { return tune_; }                  // Poly: the tuning it's following
    float WindowSeconds() const { return (float) n_ / aRate_; }
    float HopSeconds() const { return (float) hop_ / aRate_; }
    // A frame describes the window's middle, this long before the sample that completed it
    float DelaySeconds() const { return 0.5f * (float) n_ / aRate_; }
    double OpsPerSecond() const { return ops_; }              // Rough multiply-adds per second

private:
    struct Candidate { float tau; float clarity; };
    static constexpr int kMaxCandidates = 48;

    void Analyse();
    void AnalyseMono();
    void AnalysePeak();
    void AnalysePoly();
    int  Yin(Candidate *out);
    int  Autocorr(Candidate *out);
    void UpdateHeld();
    int  Pick(const Note *notes, int count) const;

    PitchConfig cfg_;
    float  inRate_ = 48000.0f, aRate_ = 12000.0f;
    int    dec_ = 4, decPhase_ = 0;
    BiquadCascade antiAlias_;

    size_t n_ = 0;              // Window (analysis samples)
    size_t fftN_ = 0;           // Mono peak: FFT length (the window, zero-padded)
    size_t tauMin_ = 2, tauMax_ = 2;
    size_t hop_ = 1, sinceHop_ = 0, filled_ = 0, write_ = 0;
    // Attacks (mono peak): the level in 2 ms blocks, the last 8 of them, and the samples since the last attack
    static constexpr int kOnsetBlocks = 10;
    size_t blockLen_ = 24, blockFill_ = 0, sinceOnset_ = 0;
    double blockAcc_ = 0.0;
    float  blockE_[kOnsetBlocks] = {};
    int    blockAt_ = 0;
    double ops_ = 0.0;

    float ring_[kMaxBuf] = {};
    float x_[kMaxBuf] = {};     // The window, oldest first
    float work_[kMaxBuf] = {};  // YIN/autocorrelation curve, or the FFT's imaginary part
    float win_[kMaxBuf] = {};   // Hann window (poly)
    float mag_[kMaxBuf / 2] = {};
    float resid_[kMaxBuf / 2] = {};
    double cum_[kMaxBuf / 2 + 1] = {};  // Running sum of the power spectrum (whitening)
    float peakHz_[kMaxBuf / 4] = {}, peakAmp_[kMaxBuf / 4] = {};  // Spectral peaks (poly), lowest first
    float peakOrig_[kMaxBuf / 4] = {};                             // Their amplitudes before any note took its share
    float tune_ = 0.0f;                                            // Poly: cents, the tuning followed
    int   peaks_ = 0;
    Fft   fft_;

    Frame raw_, held_;
    unsigned char seen_[128] = {}, missed_[128] = {};
    bool  on_[128] = {};
    float lastMidi_[128] = {}, lastStrength_[128] = {};
};
