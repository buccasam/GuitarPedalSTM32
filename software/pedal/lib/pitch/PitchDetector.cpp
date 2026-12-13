#include "lib/pitch/PitchDetector.h"

#include "lib/Module.h"  // PEDAL_COLD
#include "lib/params/ParamText.h"

#include <cmath>
#include <cstdlib>
#include <cstring>

namespace {

constexpr size_t kMask = PitchDetector::kMaxBuf - 1;
constexpr float  kFamilyTolerance = 0.1f;  // A family's representative: within this clarity of its best
constexpr float  kMultipleTolerance = 0.03f;  // Periods within 3% of a whole multiple are one family
constexpr int    kMaxHarmonics = 20;
constexpr float  kPartialTolerance = 0.0145f;  // A harmonic matches a peak within 25 cents (2^(1/48) - 1)
constexpr int    kMaxMultiple = 8;  // Poly: a high note at up to 8x a found note is that note's harmonic
constexpr int    kHighNote = 72;    // Poly: C5. Above it, notes on a found note's harmonics are dropped
constexpr float  kOctaveBelow = 0.8f;  // Poly: a note an octave lower scoring this much of it is the real one

float NoteHz(float midi) { return 440.0f * powf(2.0f, (midi - 69.0f) / 12.0f); }
float HzNote(float hz) { return 69.0f + 12.0f * log2f(hz / 440.0f); }

// Sub-sample position and value of an extremum at b, from its neighbours a and c (parabola through the three)
void Parabola(float a, float b, float c, float *shift, float *value)
{
    float den = a - 2.0f * b + c;
    *shift = den != 0.0f ? 0.5f * (a - c) / den : 0.0f;
    if (*shift > 0.5f || *shift < -0.5f) *shift = 0.0f;
    *value = b - 0.25f * (a - c) * *shift;
}

}  // namespace

PEDAL_COLD bool PitchConfig::Set(const char *key, const char *value)
{
    float v = 0.0f;
    ParseNumber(value, &v);  // Not atof: that pulls ~3 KB of strtod into the pedal's flash
    if (strcmp(key, "mode") == 0) {
        if (strcmp(value, "mono") == 0) poly = false;
        else if (strcmp(value, "poly") == 0) poly = true;
        else return false;
    } else if (strcmp(key, "algo") == 0) {
        if (strcmp(value, "yin") == 0) monoAlgo = 0;
        else if (strcmp(value, "acf") == 0) monoAlgo = 1;
        else if (strcmp(value, "peak") == 0) monoAlgo = 2;
        else return false;
    } else if (strcmp(key, "mwin") == 0) {
        if (v < 0.0f || v > 300.0f) return false;
        monoWindowMs = v;
    } else if (strcmp(key, "onset") == 0) {
        if (v < 0.0f || v > 40.0f) return false;
        onsetDb = v;
    } else if (strcmp(key, "skew") == 0) {
        if (v < 0.5f || v > 0.95f) return false;
        skew = v;
    } else if (strcmp(key, "minclarity") == 0) {
        if (v < 0.0f || v > 1.0f) return false;
        minClarity = v;
    } else if (strcmp(key, "peakdb") == 0) {
        if (v < 3.0f || v > 60.0f) return false;
        peakDb = v;
    } else if (strcmp(key, "pick") == 0) {
        if (strcmp(value, "lowest") == 0) strongest = false;
        else if (strcmp(value, "strongest") == 0) strongest = true;
        else return false;
    } else if (strcmp(key, "rate") == 0) {
        if (v < 4000.0f || v > 48000.0f) return false;
        rate = (int) v;
    } else if (strcmp(key, "low") == 0) {
        if (v < 12.0f || v > 120.0f) return false;
        lowNote = (int) v;
    } else if (strcmp(key, "high") == 0) {
        if (v < 12.0f || v > 120.0f) return false;
        highNote = (int) v;
    } else if (strcmp(key, "thresh") == 0) {
        if (v < 0.0f || v > 1.0f) return false;
        threshold = v;
    } else if (strcmp(key, "gate") == 0) {
        if (v < -120.0f || v > 0.0f) return false;
        gateDb = v;
    } else if (strcmp(key, "hop") == 0) {
        if (v < 1.0f || v > 200.0f) return false;
        hopMs = v;
    } else if (strcmp(key, "steady") == 0) {
        if (v < 1.0f || v > 20.0f) return false;
        steady = (int) v;
    } else if (strcmp(key, "maxnotes") == 0) {
        if (v < 1.0f || v > PitchDetector::kMaxNotes) return false;
        maxNotes = (int) v;
    } else if (strcmp(key, "polythresh") == 0) {
        if (v < 0.0f || v > 1.0f) return false;
        polyThreshold = v;
    } else if (strcmp(key, "window") == 0) {
        if (v < 10.0f || v > 1000.0f) return false;
        windowMs = v;
    } else if (strcmp(key, "tune") == 0) {
        if (v < -100.0f || v > 100.0f) return false;
        tuneCents = v;
    } else if (strcmp(key, "autotune") == 0) {
        autoTune = v != 0.0f;
    } else if (strcmp(key, "inharm") == 0) {
        if (v < 0.0f || v > 0.01f) return false;
        inharm = v;
    } else if (strcmp(key, "octaves") == 0) {
        if (v < 0.0f || v > 2.0f) return false;
        octaves = (int) v;
    } else if (strcmp(key, "fund") == 0) {
        if (v < 0.0f || v > 1.0f) return false;
        fundamental = v;
    } else if (strcmp(key, "octratio") == 0) {
        if (v < 0.5f || v > 10.0f) return false;
        octaveRatio = v;
    } else {
        return false;
    }
    return true;
}

PEDAL_COLD void PitchDetector::Init(float inputRate, const PitchConfig &config)
{
    cfg_ = config;
    if (cfg_.highNote < cfg_.lowNote) cfg_.highNote = cfg_.lowNote;
    inRate_ = inputRate;
    dec_ = (int) lroundf(inputRate / (float) cfg_.rate);
    if (dec_ < 1) dec_ = 1;
    aRate_ = inputRate / (float) dec_;
    decPhase_ = 0;
    if (dec_ > 1) antiAlias_.Set(FilterType::Lowpass, 0.4f * aRate_, 0.7071f, 4, inputRate);
    antiAlias_.Reset();

    double frameOps;
    if (cfg_.poly) {
        size_t want = (size_t) (cfg_.windowMs * aRate_ / 1000.0f);
        n_ = 16;
        while (n_ < want && n_ < kMaxBuf) n_ <<= 1;
        fft_.Init(n_);
        for (size_t i = 0; i < n_; i++) win_[i] = 0.5f - 0.5f * cosf(6.2831853f * (float) i / (float) n_);
        tauMin_ = tauMax_ = 0;
        // FFT (n/2 log2 n butterflies, 4 multiplies each), then each round scores every note in range
        frameOps = 2.0 * (double) n_ * log2((double) n_) +
                   (double) cfg_.maxNotes * (cfg_.highNote - cfg_.lowNote + 1) * kMaxHarmonics * 4.0;
    } else {
        size_t lo = (size_t) floorf(aRate_ / NoteHz((float) cfg_.highNote + 0.5f));
        size_t hi = (size_t) ceilf(aRate_ / NoteHz((float) cfg_.lowNote - 0.5f));
        tauMin_ = lo < 2 ? 2 : lo;
        tauMax_ = hi > kMaxBuf / 2 - 2 ? kMaxBuf / 2 - 2 : hi;
        if (tauMax_ < tauMin_ + 2) tauMax_ = tauMin_ + 2;
        n_ = 2 * tauMax_ + 2;  // Two periods of the lowest note
        size_t want = (size_t) (cfg_.monoWindowMs * aRate_ / 1000.0f);
        if (want > n_) n_ = want < kMaxBuf / 2 ? want : kMaxBuf / 2;
        if (cfg_.monoAlgo == 2) {
            fftN_ = 16;
            while (fftN_ < 2 * n_ && fftN_ < kMaxBuf / 2) fftN_ <<= 1;
            if (n_ > fftN_) n_ = fftN_;
            fft_.Init(fftN_);
            // Hann, or two half-Hanns meeting at skew (a later peak: the newest samples count most)
            for (size_t i = 0; i < n_; i++) {
                float u = (float) i / (float) n_, k = cfg_.skew;
                float phase = u < k ? 0.5f * u / k : 0.5f + 0.5f * (u - k) / (1.0f - k);
                win_[i] = 0.5f - 0.5f * cosf(6.2831853f * phase);
            }
            // FFT, then YIN over +-3% of one period
            frameOps = 2.0 * (double) fftN_ * log2((double) fftN_) + (double) (n_ - tauMax_) * 0.06 * (double) tauMax_;
        } else {
            frameOps = cfg_.monoAlgo == 0 ? (double) (n_ - tauMax_) * tauMax_ : (double) n_ * tauMax_;
        }
    }
    hop_ = (size_t) lroundf(cfg_.hopMs * aRate_ / 1000.0f);
    if (hop_ < 1) hop_ = 1;
    ops_ = (dec_ > 1 ? inputRate * 4.0 * 5.0 : 0.0) + frameOps * aRate_ / (double) hop_;

    tune_ = cfg_.tuneCents;
    sinceHop_ = filled_ = write_ = 0;
    blockLen_ = (size_t) lroundf(0.002f * aRate_);
    if (blockLen_ < 1) blockLen_ = 1;
    blockFill_ = 0;
    blockAcc_ = 0.0;
    blockAt_ = 0;
    memset(blockE_, 0, sizeof(blockE_));
    sinceOnset_ = kMaxBuf;
    memset(ring_, 0, sizeof(ring_));
    raw_ = Frame();
    held_ = Frame();
    memset(seen_, 0, sizeof(seen_));
    memset(missed_, 0, sizeof(missed_));
    memset(on_, 0, sizeof(on_));
}

bool PitchDetector::Push(float x)
{
    if (dec_ > 1) {
        x = antiAlias_.Process(x);
        if (++decPhase_ < dec_) return false;
        decPhase_ = 0;
    }
    ring_[write_] = x;
    write_ = (write_ + 1) & kMask;
    if (sinceOnset_ < kMaxBuf) sinceOnset_++;
    if (cfg_.onsetDb > 0.0f && !cfg_.poly) {
        // An attack: this block's level well over the quietest of the last few, and above the gate
        blockAcc_ += (double) x * x;
        if (++blockFill_ >= blockLen_) {
            // Against the loudest block from 6 to 20 ms ago: that spans a whole period of a low E, so a note's own
            // wave (quiet near its zero crossings) doesn't look like an attack
            float e = (float) (blockAcc_ / (double) blockLen_), before = 0.0f;
            for (int b = 2; b < kOnsetBlocks; b++) {
                float v = blockE_[(blockAt_ - b + kOnsetBlocks) % kOnsetBlocks];
                if (v > before) before = v;
            }
            const float jump = powf(10.0f, cfg_.onsetDb / 10.0f), gate = powf(10.0f, cfg_.gateDb / 10.0f);
            if (e > gate && e > jump * before) sinceOnset_ = blockLen_;
            blockE_[blockAt_] = e;
            blockAt_ = (blockAt_ + 1) % kOnsetBlocks;
            blockFill_ = 0;
            blockAcc_ = 0.0;
        }
    }
    if (filled_ < n_) filled_++;
    if (++sinceHop_ < hop_ || filled_ < n_) return false;
    sinceHop_ = 0;
    Analyse();
    return true;
}

void PitchDetector::Analyse()
{
    size_t start = (write_ - n_) & kMask;
    double sum = 0.0;
    for (size_t i = 0; i < n_; i++) {
        float v = ring_[(start + i) & kMask];
        x_[i] = v;
        sum += (double) v * v;
    }
    raw_ = Frame();
    raw_.levelDb = sum > 0.0 ? 10.0f * log10f((float) (sum / (double) n_)) : -120.0f;
    if (raw_.levelDb >= cfg_.gateDb) {
        if (cfg_.poly) AnalysePoly();
        else if (cfg_.monoAlgo == 2) AnalysePeak();
        else AnalyseMono();
    }
    UpdateHeld();
}

// YIN: d'(tau) = d(tau) / mean(d(1..tau)), d = sum of (x[j] - x[j+tau])^2 over the window
int PitchDetector::Yin(Candidate *out)
{
    size_t w = n_ - tauMax_;
    float *d = work_;
    d[0] = 1.0f;
    double total = 0.0;
    for (size_t tau = 1; tau <= tauMax_; tau++) {
        float s = 0.0f;
        for (size_t j = 0; j < w; j++) {
            float diff = x_[j] - x_[j + tau];
            s += diff * diff;
        }
        total += s;
        d[tau] = total > 0.0 ? (float) (s * (double) tau / total) : 1.0f;
    }
    int count = 0;
    for (size_t tau = tauMin_; tau < tauMax_ && count < kMaxCandidates; tau++) {
        if (!(d[tau] < d[tau - 1] && d[tau] <= d[tau + 1])) continue;
        float shift, value;
        Parabola(d[tau - 1], d[tau], d[tau + 1], &shift, &value);
        float clarity = 1.0f - value;
        if (clarity > 1.0f) clarity = 1.0f;
        if (clarity >= cfg_.threshold) out[count++] = {(float) tau + shift, clarity};
    }
    return count;
}

// McLeod: n(tau) = 2 r(tau) / m(tau), r the autocorrelation, m the energy of both overlapping parts.
// Candidates: the highest peak of each positive lobe, after the first dip below zero
int PitchDetector::Autocorr(Candidate *out)
{
    float *nsdf = work_;
    double m = 0.0;
    for (size_t j = 0; j < n_; j++) m += 2.0 * (double) x_[j] * x_[j];
    nsdf[0] = 1.0f;
    for (size_t tau = 1; tau <= tauMax_; tau++) {
        m -= (double) x_[tau - 1] * x_[tau - 1] + (double) x_[n_ - tau] * x_[n_ - tau];
        float r = 0.0f;
        for (size_t j = 0; j + tau < n_; j++) r += x_[j] * x_[j + tau];
        nsdf[tau] = m > 1e-12 ? (float) (2.0 * r / m) : 0.0f;
    }
    int count = 0;
    bool started = false, inLobe = false;
    size_t best = 0;
    auto record = [&](size_t t) {
        if (t < tauMin_ || t < 1 || t >= tauMax_ || count >= kMaxCandidates) return;
        float shift, value;
        Parabola(nsdf[t - 1], nsdf[t], nsdf[t + 1], &shift, &value);
        if (value > 1.0f) value = 1.0f;
        if (value >= cfg_.threshold) out[count++] = {(float) t + shift, value};
    };
    for (size_t tau = 1; tau < tauMax_; tau++) {
        if (!started) {
            started = nsdf[tau] < 0.0f;
            continue;
        }
        if (nsdf[tau] > 0.0f) {
            if (!inLobe || nsdf[tau] > nsdf[best]) best = tau;
            inLobe = true;
        } else if (inLobe) {
            record(best);
            inLobe = false;
        }
    }
    return count;
}

void PitchDetector::AnalyseMono()
{
    Candidate c[kMaxCandidates];
    int count = cfg_.monoAlgo == 0 ? Yin(c) : Autocorr(c);
    // Shortest period first (they come out that way)
    bool used[kMaxCandidates] = {};
    Note notes[kMaxCandidates];
    int found = 0;
    for (int i = 0; i < count; i++) {
        if (used[i]) continue;
        used[i] = true;
        int family[kMaxCandidates], size = 0;
        family[size++] = i;
        float best = c[i].clarity;
        for (int j = i + 1; j < count; j++) {
            if (used[j]) continue;
            float ratio = c[j].tau / c[i].tau;
            long k = lroundf(ratio);
            if (k >= 2 && fabsf(ratio / (float) k - 1.0f) < kMultipleTolerance) {
                used[j] = true;
                family[size++] = j;
                if (c[j].clarity > best) best = c[j].clarity;
            }
        }
        int rep = family[0];
        for (int f = 0; f < size; f++) {
            if (c[family[f]].clarity >= best - kFamilyTolerance) {
                rep = family[f];
                break;
            }
        }
        float midi = HzNote(aRate_ / c[rep].tau);
        if (midi >= (float) cfg_.lowNote - 0.5f && midi <= (float) cfg_.highNote + 0.5f) {
            notes[found++] = {midi, c[rep].clarity};
        }
    }
    int pick = Pick(notes, found);
    if (pick < 0) return;
    raw_.count = 1;
    raw_.notes[0] = notes[pick];
    raw_.main = 0;
}

void PitchDetector::AnalysePeak()
{
    // Just after an attack, only what came since: the window's older part is silence or the last note. At least
    // 6 ms of it (and two periods of the note, below)
    size_t len = n_;
    if (cfg_.onsetDb > 0.0f && sinceOnset_ < n_) {
        len = sinceOnset_;
        if (len < (size_t) (0.006f * aRate_)) return;
    }
    const float *xs = x_ + (n_ - len);
    // The window's spectrum, zero-padded: mag_ holds the real part, then the magnitude; resid_ the imaginary
    float *re = mag_, *im = resid_;
    for (size_t i = 0; i < fftN_; i++) {
        float w = len == n_ ? win_[i] : 0.5f - 0.5f * cosf(6.2831853f * (float) i / (float) len);
        re[i] = i < len ? xs[i] * w : 0.0f;
        im[i] = 0.0f;
    }
    fft_.Forward(re, im);
    const float binHz = aRate_ / (float) fftN_;
    const float lowHz = NoteHz((float) cfg_.lowNote - 0.5f), highHz = NoteHz((float) cfg_.highNote + 0.5f);
    size_t kLo = (size_t) (lowHz / binHz), kHi = (size_t) (highHz / binHz) + 2;
    if (kLo < 1) kLo = 1;
    if (kHi > fftN_ / 2 - 2) kHi = fftN_ / 2 - 2;
    for (size_t k = kLo - 1; k <= kHi + 1; k++) mag_[k] = sqrtf(re[k] * re[k] + im[k] * im[k]);
    // Peaks in range, at their interpolated frequencies
    peaks_ = 0;
    float strongest = 0.0f;
    for (size_t k = kLo; k <= kHi && peaks_ < (int) (kMaxBuf / 4); k++) {
        if (!(mag_[k] > mag_[k - 1] && mag_[k] >= mag_[k + 1]) || mag_[k] <= 0.0f) continue;
        float shift, value;
        Parabola(logf(mag_[k - 1] + 1e-12f), logf(mag_[k]), logf(mag_[k + 1] + 1e-12f), &shift, &value);
        float hz = ((float) k + shift) * binHz;
        if (hz < lowHz || hz > highHz) continue;
        peakHz_[peaks_] = hz;
        peakAmp_[peaks_] = expf(value);
        if (peakAmp_[peaks_] > strongest) strongest = peakAmp_[peaks_];
        peaks_++;
    }
    const float floor = strongest * powf(10.0f, -cfg_.peakDb / 20.0f);
    int pick = -1;
    if (cfg_.strongest) {
        for (int p = 0; p < peaks_; p++) {
            if (pick < 0 || peakAmp_[p] > peakAmp_[pick]) pick = p;
        }
        // A harmonic of a lower peak that's loud enough to be a note: that note
        for (bool moved = pick >= 0; moved;) {
            moved = false;
            for (int p = 0; p < pick; p++) {
                float ratio = peakHz_[pick] / peakHz_[p];
                long k = lroundf(ratio);
                if (peakAmp_[p] >= floor && k >= 2 && fabsf(ratio / (float) k - 1.0f) < 0.03f) {
                    pick = p;
                    moved = true;
                    break;
                }
            }
        }
    } else {
        for (int p = 0; p < peaks_ && pick < 0; p++) {
            if (peakAmp_[p] >= floor) pick = p;
        }
    }
    if (pick < 0) return;
    // The exact period: YIN's difference, normalized by both parts' energy (1 = no match), within 3%. A dip
    // inside the range: the exact period, and how clear (1 - the dip). None (other notes blur the difference
    // function): the peak's own frequency, which the interpolation already puts within a few cents. False when
    // the window doesn't hold two periods yet
    auto refine = [&](float period, float *midi, float *clarity) {
        size_t lo = (size_t) floorf(period / 1.03f), hi = (size_t) ceilf(period * 1.03f);
        if (lo < 2) lo = 2;
        if (hi > tauMax_) hi = tauMax_;
        if (hi + 2 > len / 2 || hi < lo + 2) return false;
        // Room for the range to grow by 15 % (below): the overlap is the window less the longest period
        size_t far = (size_t) ceilf(period * 1.15f) + 1;
        if (far > tauMax_ + 1) far = tauMax_ + 1;
        if (far + 2 > len / 2) far = len / 2 - 2;
        size_t w = len == n_ ? n_ - tauMax_ : len - far - 1;
        float *d = work_;
        auto diff = [&](size_t tau) {
            double s = 0.0, e = 0.0;
            for (size_t j = 0; j < w; j++) {
                float v = xs[j] - xs[j + tau];
                s += (double) v * v;
                e += (double) xs[j] * xs[j] + (double) xs[j + tau] * xs[j + tau];
            }
            d[tau] = e > 0.0 ? (float) (s / e) : 1.0f;
        };
        for (size_t tau = lo - 1; tau <= hi + 1; tau++) diff(tau);
        size_t best = lo;
        for (size_t tau = lo; tau <= hi; tau++) {
            if (d[tau] < d[best]) best = tau;
        }
        // The lowest point at an edge: the peak was off (a short window places it roughly). Follow the slope
        // down, up to 15 % (a short window's peak can be that far out; not so far as another note of a chord)
        const size_t lowest = (size_t) floorf(period / 1.15f) > 2 ? (size_t) floorf(period / 1.15f) : 2;
        while (best == lo && lo > lowest && d[lo - 1] < d[lo]) {
            lo--;
            best = lo;
            diff(lo - 1);
        }
        while (best == hi && hi + 1 < far && d[hi + 1] < d[hi]) {
            hi++;
            best = hi;
            diff(hi + 1);
        }
        float shift = 0.0f, value = d[best];
        if (best > lo && best < hi) {
            Parabola(d[best - 1], d[best], d[best + 1], &shift, &value);
            *midi = HzNote(aRate_ / ((float) best + shift));
        } else {
            *midi = HzNote(aRate_ / period);
        }
        *clarity = value < 1.0f ? 1.0f - value : 0.0f;
        return true;
    };
    float period = aRate_ / peakHz_[pick], midi, clarity;
    if (!refine(period, &midi, &clarity)) return;
    // A note with a weak fundamental (a low string's attack) can look like its own octave: if the period twice
    // as long repeats much more clearly, that's the note
    float midi2, clarity2;
    if (clarity < 0.6f && HzNote(0.5f * peakHz_[pick]) >= (float) cfg_.lowNote - 0.5f &&
        refine(2.0f * period, &midi2, &clarity2) && clarity2 > clarity + 0.25f) {
        midi = midi2;
        clarity = clarity2;
    }
    if (clarity < cfg_.minClarity) return;
    raw_.count = 1;
    raw_.notes[0] = {midi, clarity};
    raw_.main = 0;
}

void PitchDetector::AnalysePoly()
{
    size_t half = n_ / 2;
    for (size_t i = 0; i < n_; i++) {
        x_[i] *= win_[i];
        work_[i] = 0.0f;
    }
    fft_.Forward(x_, work_);
    // Spectral whitening (Klapuri): divide each bin by the spectrum's local level to the power 0.67, so the
    // spectrum's broad shape (loud lows, quiet highs) no longer decides which notes win, only its peaks.
    // "Local" is +-(50 Hz + 20%): like the ear's critical bands, wide enough at the bottom to hold several
    // harmonics, so a low peak isn't measured mostly against itself. Running sums keep it one pass
    const float binHz = aRate_ / (float) n_;
    float *power = resid_;
    for (size_t k = 0; k < half; k++) power[k] = x_[k] * x_[k] + work_[k] * work_[k];
    double *cum = cum_;
    cum[0] = 0.0;
    for (size_t k = 0; k < half; k++) cum[k + 1] = cum[k] + power[k];
    for (size_t k = 0; k < half; k++) {
        float width = (50.0f / binHz) + 0.2f * (float) k;
        long lo = (long) ((float) k - width), hi = (long) ((float) k + width) + 1;
        if (lo < 1) lo = 1;
        if (hi > (long) half) hi = (long) half;
        if (hi <= lo) hi = lo + 1;
        float mean = (float) ((cum[hi] - cum[lo]) / (double) (hi - lo));
        mag_[k] = mean > 1e-20f ? sqrtf(power[k]) * powf(mean, -0.335f) : 0.0f;  // |X| / rms^0.67
    }
    // The spectrum's peaks, each at its exact frequency (a parabola through the log magnitudes of the
    // peak bin and its neighbours), lowest first. Harmonics are matched to these, not to bins: at low
    // frequencies a semitone is narrower than a bin, and a bin-wide search would let a note's neighbour
    // claim its peaks
    const float top = 0.45f * aRate_;
    peaks_ = 0;
    for (size_t k = 2; k + 2 < half && peaks_ < (int) (kMaxBuf / 4); k++) {
        if (!(mag_[k] > mag_[k - 1] && mag_[k] >= mag_[k + 1]) || mag_[k] <= 0.0f) continue;
        float a = logf(mag_[k - 1] + 1e-12f), b = logf(mag_[k]), cc = logf(mag_[k + 1] + 1e-12f);
        float shift, value;
        Parabola(a, b, cc, &shift, &value);
        peakHz_[peaks_] = ((float) k + shift) * binHz;
        peakAmp_[peaks_] = expf(value);
        peaks_++;
    }
    // The peak nearest hz, if it's within 25 cents; -1 if none. Tighter than half a semitone, so a low
    // note's out-of-tune harmonics (the 7th is 31 cents flat) don't count as notes of their own
    auto nearest = [&](float hz) {
        int lo = 0, hi = peaks_ - 1;
        if (hi < 0) return -1;
        while (lo < hi) {
            int mid = (lo + hi) / 2;
            if (peakHz_[mid] < hz) lo = mid + 1;
            else hi = mid;
        }
        int best = lo;
        if (lo > 0 && fabsf(peakHz_[lo - 1] - hz) < fabsf(peakHz_[lo] - hz)) best = lo - 1;
        return fabsf(peakHz_[best] / hz - 1.0f) < kPartialTolerance ? best : -1;
    };
    const float tuned = tune_ / 100.0f;  // Semitones
    auto noteHz = [&](int midi) { return NoteHz((float) midi + tuned); };
    // Harmonic h of f0: a stiff string's are a little sharp, more so the higher they go
    const float inharm = cfg_.inharm;
    auto partial = [&](float f0, int h) { return (float) h * f0 * (inharm > 0.0f ? sqrtf(1.0f + inharm * (float) (h * h)) : 1.0f); };
    for (int p = 0; p < peaks_; p++) peakOrig_[p] = peakAmp_[p];
    // Score of a note: Klapuri's weighted sum of the (remaining) peaks at its harmonics
    auto score = [&](int midi) {
        float f0 = noteHz(midi), s = 0.0f;
        if (cfg_.fundamental > 0.0f) {
            float strongest = 0.0f, fund = 0.0f;
            for (int h = 1; h <= 4 && partial(f0, h) < top; h++) {
                int p = nearest(partial(f0, h));
                float a = p >= 0 ? peakOrig_[p] : 0.0f;
                if (h == 1) fund = a;
                if (a > strongest) strongest = a;
            }
            if (fund <= cfg_.fundamental * strongest) return 0.0f;
        }
        for (int h = 1; h <= kMaxHarmonics && partial(f0, h) < top; h++) {
            int p = nearest(partial(f0, h));
            if (p >= 0) s += (f0 + 27.0f) / ((float) h * f0 + 320.0f) * peakAmp_[p];
        }
        return s;
    };
    bool taken[128] = {};

    Note notes[kMaxNotes];
    int found = 0;
    float first = 0.0f;
    while (found < cfg_.maxNotes) {
        int best = -1;
        float bestScore = 0.0f;
        for (int m = cfg_.lowNote; m <= cfg_.highNote; m++) {
            if (m < 0 || m > 127 || taken[m]) continue;
            float s = score(m);
            if (s > bestScore) {
                bestScore = s;
                best = m;
            }
        }
        if (best < 0 || bestScore <= 0.0f) break;
        // A note's harmonics include every harmonic of the note an octave up (and an octave and a fifth
        // up, its 3rd harmonic), so those can score about as well. If the note that far below scores
        // nearly as well as the winner, it's the real note (a real note up there leaves most of the lower
        // one's harmonics empty: it scores far less)
        for (bool moved = true; moved;) {
            moved = false;
            static const int kBelow[] = {12, 19};
            for (int down : kBelow) {
                if (best - down < cfg_.lowNote || taken[best - down]) continue;
                float below = score(best - down);
                if (below < kOctaveBelow * bestScore) continue;
                best -= down;
                bestScore = below > bestScore ? below : bestScore;
                moved = true;
                break;
            }
        }
        if (found == 0) first = bestScore;
        else if (bestScore < cfg_.polyThreshold * first) break;
        taken[best] = true;
        notes[found++] = {(float) best, bestScore / first};

        // Take its harmonics out, each only as far as its neighbours suggest (spectral smoothness), so a
        // harmonic it shares with another note keeps that note's part
        float f0 = noteHz(best), amp[kMaxHarmonics] = {};
        int at[kMaxHarmonics], hs = 0;
        for (int h = 1; h <= kMaxHarmonics && partial(f0, h) < top; h++, hs++) {
            at[hs] = nearest(partial(f0, h));
            amp[hs] = at[hs] >= 0 ? peakAmp_[at[hs]] : 0.0f;
        }
        for (int i = 0; i < hs; i++) {
            if (at[i] < 0 || amp[i] <= 0.0f) continue;
            float prev = i > 0 ? amp[i - 1] : amp[i], next = i + 1 < hs ? amp[i + 1] : amp[i];
            float smooth = (prev + amp[i] + next) / 3.0f;
            peakAmp_[at[i]] -= smooth < amp[i] ? smooth : amp[i];
        }
    }
    // Follow the tuning: where the notes' fundamentals actually are, against the equal-tempered grid,
    // weighted by how strong they are (within 50 cents of where they're expected, so a neighbour can't pull)
    if (cfg_.autoTune && found > 0) {
        float sum = 0.0f, weight = 0.0f;
        for (int i = 0; i < found; i++) {
            float hz = noteHz((int) notes[i].midi);
            int lo = 0, hi = peaks_ - 1;
            while (lo < hi) {
                int mid = (lo + hi) / 2;
                if (peakHz_[mid] < hz) lo = mid + 1;
                else hi = mid;
            }
            int p = lo;
            if (lo > 0 && fabsf(peakHz_[lo - 1] - hz) < fabsf(peakHz_[lo] - hz)) p = lo - 1;
            if (p < 0 || peaks_ == 0) continue;
            float cents = 1200.0f * log2f(peakHz_[p] / NoteHz(notes[i].midi));
            if (fabsf(cents - tune_) > 50.0f) continue;
            sum += cents * peakOrig_[p];
            weight += peakOrig_[p];
        }
        if (weight > 0.0f) tune_ += 0.1f * (sum / weight - tune_);
    }
    // Lowest first
    for (int i = 1; i < found; i++) {
        for (int j = i; j > 0 && notes[j].midi < notes[j - 1].midi; j--) {
            Note t = notes[j];
            notes[j] = notes[j - 1];
            notes[j - 1] = t;
        }
    }
    // A high note (C5 up) on a whole multiple (2x to 8x) of a lower note found is most likely that note's
    // harmonic, left over because the removal takes out only part of each (A3's 3rd harmonic reads as E5).
    // It goes, whichever was found first. Lower down, real chord tones sit on multiples all the time (B3 is
    // 3x E2 in an E chord), so there only octave doublings go (C4 over C3): they don't change the chord
    // An octave (or two, three) above a lower note: with octaves=0 always dropped; 1, kept; 2, kept only if the
    // lower note's even harmonics (which the octave shares) stand out from the odd ones around them
    auto octavePlayed = [&](int low) {
        if (cfg_.octaves == 1) return true;
        if (cfg_.octaves == 0) return false;
        float f0 = noteHz(low), even = 0.0f, odd = 0.0f;
        for (int h = 2; h <= 8 && partial(f0, h + 1) < top; h += 2) {
            int pe = nearest(partial(f0, h)), pa = nearest(partial(f0, h - 1)), pb = nearest(partial(f0, h + 1));
            even += pe >= 0 ? peakOrig_[pe] : 0.0f;
            odd += 0.5f * ((pa >= 0 ? peakOrig_[pa] : 0.0f) + (pb >= 0 ? peakOrig_[pb] : 0.0f));
        }
        return even > cfg_.octaveRatio * odd;
    };
    raw_.count = 0;
    for (int j = 0; j < found; j++) {
        bool harmonic = false;
        for (int i = 0; i < raw_.count && !harmonic; i++) {
            float ratio = NoteHz(notes[j].midi) / NoteHz(raw_.notes[i].midi);
            long k = lroundf(ratio);
            bool octave = k == 2 || k == 4 || k == 8;
            harmonic = k >= 2 && k <= kMaxMultiple && (octave || notes[j].midi >= (float) kHighNote) &&
                       fabsf(ratio / (float) k - 1.0f) < kPartialTolerance;
            if (harmonic && octave && notes[j].midi < (float) kHighNote && octavePlayed((int) raw_.notes[i].midi)) harmonic = false;
        }
        if (!harmonic) raw_.notes[raw_.count++] = notes[j];
    }
    raw_.main = Pick(raw_.notes, raw_.count);
}

int PitchDetector::Pick(const Note *notes, int count) const
{
    int pick = -1;
    for (int i = 0; i < count; i++) {
        if (pick < 0) pick = i;
        else if (cfg_.strongest ? notes[i].strength > notes[pick].strength : notes[i].midi < notes[pick].midi) pick = i;
    }
    return pick;
}

void PitchDetector::UpdateHeld()
{
    bool present[128] = {};
    for (int i = 0; i < raw_.count; i++) {
        long k = lroundf(raw_.notes[i].midi);
        if (k < 0 || k > 127) continue;
        present[k] = true;
        lastMidi_[k] = raw_.notes[i].midi;
        lastStrength_[k] = raw_.notes[i].strength;
    }
    int arrived = -1;
    for (int k = 0; k < 128; k++) {
        if (present[k]) {
            if (seen_[k] < 255) seen_[k]++;
            missed_[k] = 0;
            if (!on_[k] && seen_[k] >= cfg_.steady) {
                on_[k] = true;
                arrived = k;
            }
        } else {
            seen_[k] = 0;
            if (on_[k] && ++missed_[k] >= cfg_.steady) {
                on_[k] = false;
                missed_[k] = 0;
            }
        }
    }
    if (!cfg_.poly && arrived >= 0) {
        for (int k = 0; k < 128; k++) on_[k] = k == arrived;  // One note: a new one replaces the old
    }

    held_ = Frame();
    held_.levelDb = raw_.levelDb;
    for (int k = 0; k < 128 && held_.count < kMaxNotes; k++) {
        if (on_[k]) held_.notes[held_.count++] = {lastMidi_[k], lastStrength_[k]};
    }
    if (raw_.main >= 0) {
        long k = lroundf(raw_.notes[raw_.main].midi);
        for (int i = 0; i < held_.count; i++) {
            if (lroundf(held_.notes[i].midi) == k) held_.main = i;
        }
    }
    if (held_.main < 0) held_.main = Pick(held_.notes, held_.count);
}
