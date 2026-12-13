#include "effects/synth/Synth.h"

#include <cmath>

#include "lib/mod/ModMatrix.h"
#include "lib/pitch/PitchFollow.h"

namespace {

const char *const kWaveLabels[] = {"sine", "triangle", "square", "saw-up", "saw-down"};
const char *const kOctaveLabels[] = {"-2", "-1", "0", "+1", "+2"};
const char *const kEnvLabels[] = {"own", "env1", "env2", "env3", "env4"};

enum { kWave, kOctave, kGain, kEnv, kAttack, kHold, kRelease };
const ParamDesc kParams[] = {
    {"wave",    "Wave",    0.0f,   4.0f,    0.0f,   "",   Curve::Stepped, kWaveLabels},
    {"octave",  "Octave",  -2.0f,  2.0f,    0.0f,   "",   Curve::Stepped, kOctaveLabels},
    {"gain",    "Gain",    -24.0f, 12.0f,   0.0f,   "dB", Curve::Linear},
    {"env",     "Envelope", 0.0f,  4.0f,    0.0f,   "",   Curve::Stepped, kEnvLabels},
    {"attack",  "Attack",  1.0f,   2000.0f, 10.0f,  "ms", Curve::Log},
    {"hold",    "Hold",    0.0f,   2000.0f, 80.0f,  "ms", Curve::Linear},
    {"release", "Release", 1.0f,   5000.0f, 250.0f, "ms", Curve::Log},
};

constexpr float kExtAttackMs = 5.0f;    // With an input envelope: just enough to start a note without a click
constexpr float kExtReleaseMs = 30.0f;  // ... and to let go of a note the detector replaced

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

}  // namespace

// Everything but the per-sample loop (Process, Wave) is built for size (cold): it runs once a block at most, and
// the STM32H7B0's 128 KB of flash is tight once the pitch detector is in

PEDAL_COLD const ParamDesc *Synth::Params(size_t &count) const
{
    count = sizeof(kParams) / sizeof(kParams[0]);
    return kParams;
}

PEDAL_COLD void Synth::Init(float sampleRate)
{
    sampleRate_ = sampleRate;
    for (Voice &v : voices_) v = Voice();
    count_ = 1;
    voiceScale_ = 0.5f;
    bench_ = false;
}

PEDAL_COLD void Synth::Update(const float *p, const Context &ctx)
{
    wave_ = (int) lroundf(p[kWave]);
    int octave = (int) lroundf(p[kOctave]);
    gain_ = powf(10.0f, p[kGain] / 20.0f);
    envSource_ = (int) lroundf(p[kEnv]);
    bool own = envSource_ == 0;
    attackStep_ = 1.0f / (0.001f * (own ? p[kAttack] : kExtAttackMs) * sampleRate_);
    releaseStep_ = 1.0f / (0.001f * p[kRelease] * sampleRate_);
    holdSamples_ = own ? 0.001f * p[kHold] * sampleRate_ : 0.0f;
    if (octave != octave_) {
        octave_ = octave;
        for (Voice &v : voices_) v.midi = -1000.0f;  // Every voice's pitch again
    }

    extEnvTarget_ = 1.0f;
    if (!own) {
        int src = (int) ModSource::Env1 + envSource_ - 1;
        extEnvTarget_ = ctx.sources ? ctx.sources[src] : 0.0f;
    }
    if (bench_) return;
    if (ctx.pitch && ctx.pitch->held) {
        if (ctx.pitch->voices != count_) {
            count_ = ctx.pitch->voices < 1 ? 1 : ctx.pitch->voices > kMaxVoices ? kMaxVoices : ctx.pitch->voices;
            voiceScale_ = 0.5f / sqrtf((float) count_);
        }
        Follow(*ctx.pitch);
    } else {
        for (int i = 0; i < kMaxVoices; i++) {  // No detector (a chain without pitch settings): nothing to play
            if (voices_[i].held) {
                voices_[i].held = false;
                voices_[i].stage = Stage::Release;
            }
        }
    }
}

PEDAL_COLD void Synth::SetPitch(Voice &v, float midi)
{
    if (midi == v.midi) return;
    v.midi = midi;
    float hz = 440.0f * exp2f((midi + 12.0f * (float) octave_ - 69.0f) / 12.0f);
    v.inc = fminf(hz / sampleRate_, 0.45f);
}

PEDAL_COLD void Synth::NoteOn(Voice &v, int note, float midi, float strength)
{
    if (v.stage == Stage::Off) {
        v.phase = 0.0f;
        v.env = 0.0f;
        v.amp = strength * gain_ * voiceScale_;
    }
    v.note = note;
    v.held = true;
    v.fast = false;
    v.stage = Stage::Attack;  // From wherever its envelope is: a re-picked note doesn't click
    v.midi = -1000.0f;
    SetPitch(v, midi);
    v.ampTarget = strength * gain_ * voiceScale_;
}

// Matches the detected notes to voices: a note already playing keeps its voice; a new one takes a free voice
// (or the quietest letting go); a voice whose note has gone lets go (own envelope: hold, then release).
PEDAL_COLD void Synth::Follow(const PitchFollow &pf)
{
    PitchDetector::Frame f = *pf.held;  // A copy: the main loop may publish the next one meanwhile
    bool own = envSource_ == 0;

    if (count_ == 1) {
        Voice &v = voices_[0];
        if (f.main >= 0 && f.main < f.count) {
            const PitchDetector::Note &n = f.notes[f.main];
            int key = (int) lroundf(n.midi);
            if (v.held && v.note == key) {
                SetPitch(v, n.midi);  // Exact pitch: bends and vibrato
                v.ampTarget = n.strength * gain_ * voiceScale_;
            } else {
                NoteOn(v, key, n.midi, n.strength);
            }
        } else if (v.held) {
            v.held = false;
            if (own) {  // An input envelope keeps the last note sounding, at its level
                v.stage = Stage::Hold;
                v.holdLeft = holdSamples_;
            }
        }
        return;
    }

    // Chords: at most count_ notes, the strongest if the detector found more
    int pick[kMaxVoices], picked = 0;
    for (int i = 0; i < f.count && i < PitchDetector::kMaxNotes; i++) {
        if (picked < count_) {
            pick[picked++] = i;
        } else {
            int weakest = 0;
            for (int k = 1; k < picked; k++) {
                if (f.notes[pick[k]].strength < f.notes[pick[weakest]].strength) weakest = k;
            }
            if (f.notes[i].strength > f.notes[pick[weakest]].strength) pick[weakest] = i;
        }
    }
    bool matched[kMaxVoices] = {};
    bool placed[kMaxVoices] = {};
    for (int k = 0; k < picked; k++) {
        const PitchDetector::Note &n = f.notes[pick[k]];
        int key = (int) lroundf(n.midi);
        for (int i = 0; i < count_; i++) {
            Voice &v = voices_[i];
            if (!matched[i] && v.stage != Stage::Off && v.note == key) {
                if (v.held && v.stage != Stage::Release) {
                    SetPitch(v, n.midi);
                    v.ampTarget = n.strength * gain_ * voiceScale_;
                } else {
                    NoteOn(v, key, n.midi, n.strength);  // Back before it had gone
                }
                matched[i] = placed[k] = true;
                break;
            }
        }
    }
    for (int k = 0; k < picked; k++) {
        if (placed[k]) continue;
        const PitchDetector::Note &n = f.notes[pick[k]];
        int best = -1;
        for (int i = 0; i < count_; i++) {
            if (matched[i]) continue;
            const Voice &v = voices_[i];
            if (v.stage == Stage::Off) { best = i; break; }
            if (!v.held && (best < 0 || v.env < voices_[best].env)) best = i;
        }
        if (best < 0) continue;  // Every voice is playing a note still detected
        NoteOn(voices_[best], (int) lroundf(n.midi), n.midi, n.strength);
        matched[best] = true;
    }
    for (int i = 0; i < count_; i++) {
        Voice &v = voices_[i];
        if (matched[i] || v.stage == Stage::Off) continue;
        if (v.held) {
            v.held = false;
            if (own) {
                v.stage = Stage::Hold;
                v.holdLeft = holdSamples_;
            }
        }
        // An input envelope shapes the fade; but notes the detector replaced give way quickly
        if (!own && f.count > 0 && v.stage != Stage::Release) {
            v.stage = Stage::Release;
            v.fast = true;
        }
    }
}

float Synth::Wave(float t, float dt) const
{
    switch (wave_) {
    case 0: {  // Sine: a parabola, refined (within 0.1%), much cheaper than sinf
        float x = 2.0f * t - 1.0f;
        float y = 4.0f * x * (1.0f - fabsf(x));
        return -(0.225f * (y * fabsf(y) - y) + y);
    }
    case 1:  // Triangle: its harmonics fall fast, so the plain one is clean enough
        return 4.0f * fabsf(t - 0.5f) - 1.0f;
    case 2: {
        float s = t < 0.5f ? 1.0f : -1.0f;
        float t2 = t + 0.5f;
        if (t2 >= 1.0f) t2 -= 1.0f;
        return s + Blep(t, dt) - Blep(t2, dt);
    }
    case 3:
        return 2.0f * t - 1.0f - Blep(t, dt);
    default:
        return 1.0f - 2.0f * t + Blep(t, dt);
    }
}

void Synth::Process(float *out, size_t frames)
{
    for (size_t i = 0; i < frames; i++) out[i] = 0.0f;
    float ext0 = extEnv_;
    float extStep = (extEnvTarget_ - extEnv_) / (float) frames;
    extEnv_ = extEnvTarget_;
    float fastStep = 1.0f / (0.001f * kExtReleaseMs * sampleRate_);

    for (int k = 0; k < count_; k++) {
        Voice &v = voices_[k];
        if (v.stage == Stage::Off) continue;
        float amp = v.amp;
        float ampStep = (v.ampTarget - v.amp) / (float) frames;
        float rel = v.fast ? fastStep : releaseStep_;
        float ext = ext0;
        for (size_t i = 0; i < frames; i++) {
            switch (v.stage) {
            case Stage::Attack:
                v.env += attackStep_;
                if (v.env >= 1.0f) {
                    v.env = 1.0f;
                    v.stage = Stage::Sustain;
                }
                break;
            case Stage::Hold:
                v.holdLeft -= 1.0f;
                if (v.holdLeft <= 0.0f) v.stage = Stage::Release;
                break;
            case Stage::Release:
                v.env -= rel;
                if (v.env <= 0.0f) {
                    v.env = 0.0f;
                    v.stage = Stage::Off;
                    v.note = -1;
                    v.held = false;
                }
                break;
            default:
                break;
            }
            if (v.stage == Stage::Off) break;
            amp += ampStep;
            ext += extStep;
            out[i] += Wave(v.phase, v.inc) * amp * v.env * ext;
            v.phase += v.inc;
            if (v.phase >= 1.0f) v.phase -= 1.0f;
        }
        v.amp = v.ampTarget;
    }
}

PEDAL_COLD bool Synth::BenchRun(float *buf, size_t frames)
{
    if (!bench_) {  // Every voice on, a chord's worth of notes, held
        bench_ = true;
        count_ = kMaxVoices;
        voiceScale_ = 0.5f / sqrtf((float) count_);
        for (int i = 0; i < kMaxVoices; i++) NoteOn(voices_[i], 40 + 5 * i, (float) (40 + 5 * i), 1.0f);
    }
    for (Voice &v : voices_) {
        v.held = true;
        if (v.stage != Stage::Attack) v.stage = Stage::Sustain;
        v.env = fmaxf(v.env, 0.5f);
    }
    Process(buf, frames);
    return true;
}
