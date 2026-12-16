// render: runs an audio file through a chain on the PC, with the same code as the pedal.
//
//   render.sh <chain> [options] <in.wav|mp3|flac | gen:...> <out.wav>
//
// WAV files play at their own sample rate. MP3 and FLAC files are mixed down to mono and converted to
// 48 kHz (they need software/deps/miniaudio). The output is always a 24-bit WAV.
//
// Options:
//   --cmd "<command>"           run a command before starting: any console command (app/Commands.h),
//                               e.g. "set lpf.freq 800", "route knob1 flinch.duty", "unroute all"
//   --set "<id> <value>"        same as --cmd "set <id> <value>"
//   --at <seconds> "<command>"  run a command part-way through ("--at 1.5 'set flinch.hold 1'").
//                               "source knob1 0.8" turns a knob, "source fs1 1" presses a footswitch
//   --bpm <value>               tempo (default 120). "bpm <value>" also works as a command
//   --len <seconds>             length of a generated input (default 4)
//   --tail <seconds>            silence added after the input, to hear tails (default 0)
//   --list                      print the chain's parameters and exit
//   --dry <out.wav>             also write the input (generated or read, tail added), for before/after
//   --trace-out <file.json>     what the engine did, for the web app to show while the render plays: {"rate",
//                               "chunk", "lines": [...]}, a line as --live's (below) per chunk of frames
//   --live                      instead of an output file: loop the input for as long as asked, for
//                               scripts (DEVELOPMENT.md). Prints "live <sample rate> <input frames>", then reads
//                               lines from stdin: "run <n>" writes the next n frames as raw 32-bit floats,
//                               n before then n after, then a line "lfo <a> <b> <c> <d> [<id>=<value> ...]"
//                               (swept parameters' current values); anything else is a command (its output
//                               goes to stderr)
//   --pitch "<settings>"        also run the pitch detector (lib/pitch) over the input, and write what it finds
//                               to --pitch-out. Settings are name=value, space separated, as PitchConfig::Set
//                               takes them: "mode=poly rate=12000 low=40 high=88 thresh=0.85 pick=lowest"
//   --pitch-out <file.json>     where: {"rate", "window", "hop", "delay", "ops", "frames": [[seconds, level dB,
//                               held main index, [[midi, strength], ...] found, [[midi, strength], ...] held]]}
//   --pitch-of in|out           detect on the input (default) or on the chain's output
//   With --cmd and no files, runs the commands without audio and exits ("--cmd list --cmd dump")
//
// Generated inputs, instead of a file:
//   gen:pluck[:<Hz>]   plucked-string notes (root, 5th, octave, 5th), one every 0.5 s. Default 110 Hz
//   gen:sine[:<Hz>]    sine at -6 dBFS. Default 440 Hz
//   gen:sweep          sine sweeping 20 Hz -> 20 kHz (log) at -6 dBFS
//   gen:noise          white noise at -12 dBFS
//   gen:impulse        a single full-scale sample at the start, then silence (filter responses)
//   gen:chords         strummed guitar chords, one a second: C, Am, F, G7, Cmaj7, Em, D, E7 (pitch detection)
//
// Audio runs in 12-frame blocks, like the pedal; commands run, and the mod matrix updates, between blocks.
// The knobs and switches start at 0 and stay untouched (their routes don't take over) until a
// "source" command moves them.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <string>
#include <vector>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

#include "Wav.h"
#include "app/Chain.h"
#include "app/Commands.h"
#include "app/Engine.h"
#include "lib/params/ParamText.h"
#include "lib/pitch/PitchDetector.h"

namespace {

constexpr size_t kBlock = 12;

struct Event {
    double      time;
    std::string command;
};

void Usage()
{
    fprintf(stderr,
            "usage: render.sh <chain> [--cmd \"<command>\"] [--set \"<id> <value>\"] [--at <s> \"<command>\"]\n"
            "                 [--bpm <v>] [--len <s>] [--tail <s>] [--list] [--pitch \"<settings>\" --pitch-out <f.json> [--pitch-of in|out]]\n"
            "                 <in.wav|mp3|flac | gen:pluck|sine|sweep|noise|impulse|chords> <out.wav>\n");
}

// A level to print: silence is -inf, which JSON doesn't have
double Db(float db) { return db > -120.0f ? db : -120.0; }

bool liveMode = false;  // stdout carries audio: all text goes to stderr

// Commands' output: errors to stderr, results ("get", "routes", ...) to stdout, "ok" dropped
void PrintOutput(const char *text)
{
    if (strncmp(text, "err", 3) == 0 || (liveMode && strcmp(text, "ok\n") != 0)) {
        fputs(text, stderr);
    } else if (strcmp(text, "ok\n") != 0) {
        fputs(text, stdout);
    }
}

bool Apply(const Event &ev)
{
    if (Commands_Run(ev.command.c_str(), PrintOutput)) return true;
    fprintf(stderr, "  in command '%s'\n", ev.command.c_str());
    return false;
}

void List()
{
    ParamRegistry &reg = Engine::Params();
    printf("chain %s\n", kChainName);
    for (size_t i = 0; i < reg.Count(); i++) {
        const ParamDesc &d = reg.Desc((int) i);
        char id[64], mn[16], mx[16], df[16];
        reg.FullId((int) i, id, sizeof(id));
        FormatValue(d.min, mn, sizeof(mn));
        FormatValue(d.max, mx, sizeof(mx));
        FormatValue(d.def, df, sizeof(df));
        printf("  %-18s %-12s %s..%s %s, default %s", id, d.name, mn, mx, d.unit, df);
        if (d.labels) {
            printf("  [");
            long n = lroundf(d.max - d.min);
            for (long l = 0; l <= n; l++) printf("%s%s", l ? " " : "", d.labels[l]);
            printf("]");
        }
        printf("\n");
    }
}

bool Generate(const std::string &spec, float rate, double seconds, Audio &audio)
{
    std::string kind = spec.substr(4);
    double arg = 0;
    size_t colon = kind.find(':');
    if (colon != std::string::npos) {
        arg = atof(kind.substr(colon + 1).c_str());
        kind = kind.substr(0, colon);
    }
    size_t n = (size_t) (seconds * rate);
    audio.sampleRate = rate;
    audio.samples.assign(n, 0.0f);
    std::mt19937 rng(1);
    std::uniform_real_distribution<float> uni(-1.0f, 1.0f);

    if (kind == "sine") {
        double f = arg > 0 ? arg : 440.0;
        for (size_t i = 0; i < n; i++) audio.samples[i] = 0.5f * (float) sin(2 * M_PI * f * i / rate);
    } else if (kind == "sweep") {
        double f0 = 20, f1 = 20000, k = log(f1 / f0) / seconds, phase = 0;
        for (size_t i = 0; i < n; i++) {
            phase += 2 * M_PI * f0 * exp(k * i / rate) / rate;
            audio.samples[i] = 0.5f * (float) sin(phase);
        }
    } else if (kind == "noise") {
        for (size_t i = 0; i < n; i++) audio.samples[i] = 0.25f * uni(rng);
    } else if (kind == "impulse") {
        if (n) audio.samples[0] = 1.0f;
    } else if (kind == "pluck") {
        // Karplus-Strong: a noise burst circulating through a delay line with an averaging filter
        double root = arg > 0 ? arg : 110.0;
        const double ratios[] = {1.0, 1.5, 2.0, 1.5};
        std::vector<float> line;
        size_t pos = 0, note = 0, period = (size_t) (0.5 * rate);
        for (size_t i = 0; i < n; i++) {
            if (i % period == 0) {
                line.assign((size_t) (rate / (root * ratios[note++ % 4])), 0.0f);
                for (float &s : line) s = 0.6f * uni(rng);
                pos = 0;
            }
            size_t next = (pos + 1) % line.size();
            float out = line[pos];
            line[pos] = 0.498f * (line[pos] + line[next]);
            pos = next;
            audio.samples[i] = out;
        }
    } else if (kind == "chords") {
        // Karplus-Strong strings, strummed low to high 15 ms apart, a chord a second (standard voicings)
        static const int kChords[][7] = {
            {48, 52, 55, 60, 64, 0},      // C     x32010
            {45, 52, 57, 60, 64, 0},      // Am    x02210
            {41, 48, 53, 57, 60, 65, 0},  // F     133211
            {43, 47, 50, 55, 59, 65, 0},  // G7    320001
            {48, 52, 55, 59, 64, 0},      // Cmaj7 x32000
            {40, 47, 52, 55, 59, 64, 0},  // Em    022000
            {50, 57, 62, 66, 0},          // D     xx0232
            {40, 47, 50, 56, 59, 64, 0},  // E7    020100
        };
        struct String { std::vector<float> line; size_t pos = 0; };
        String strings[6];
        size_t chordLen = (size_t) rate, strum = (size_t) (0.015 * rate);
        for (size_t i = 0; i < n; i++) {
            size_t c = (i / chordLen) % 8, at = i % chordLen;
            if (at % strum == 0 && at / strum < 6 && kChords[c][at / strum]) {
                String &st = strings[at / strum];
                double hz = 440.0 * pow(2.0, (kChords[c][at / strum] - 69) / 12.0);
                st.line.assign((size_t) lround(rate / hz), 0.0f);
                for (float &s : st.line) s = 0.25f * uni(rng);
                st.pos = 0;
            }
            float out = 0.0f;
            for (String &st : strings) {
                if (st.line.empty()) continue;
                size_t next = (st.pos + 1) % st.line.size();
                float v = st.line[st.pos];
                st.line[st.pos] = 0.4985f * (v + st.line[next]);
                st.pos = next;
                out += v;
            }
            audio.samples[i] = out;
        }
    } else {
        fprintf(stderr, "unknown generator '%s'\n", spec.c_str());
        return false;
    }
    return true;
}

}  // namespace

// Runs the pitch detector over samples and writes what it finds as JSON (see --pitch-out above)
bool DetectPitch(const std::vector<float> &s, float rate, const std::string &settings, const std::string &path)
{
    PitchConfig cfg;
    size_t p = 0;
    while (p < settings.size()) {
        size_t end = settings.find(' ', p);
        if (end == std::string::npos) end = settings.size();
        std::string word = settings.substr(p, end - p);
        p = end + 1;
        if (word.empty()) continue;
        size_t eq = word.find('=');
        if (eq == std::string::npos || !cfg.Set(word.substr(0, eq).c_str(), word.substr(eq + 1).c_str())) {
            fprintf(stderr, "pitch: bad setting '%s'\n", word.c_str());
            return false;
        }
    }
    static PitchDetector det;  // Big (its buffers): not on the stack
    det.Init(rate, cfg);
    FILE *f = fopen(path.c_str(), "w");
    if (!f) {
        fprintf(stderr, "can't write %s\n", path.c_str());
        return false;
    }
    fprintf(f, "{\"rate\": %.1f, \"window\": %.5f, \"hop\": %.5f, \"delay\": %.5f, \"ops\": %.0f, \"frames\": [",
            det.Rate(), det.WindowSeconds(), det.HopSeconds(), det.DelaySeconds(), det.OpsPerSecond());
    auto notes = [&](const PitchDetector::Frame &fr) {
        fprintf(f, "[");
        for (int i = 0; i < fr.count; i++) {
            fprintf(f, "%s[%.3f, %.3f]", i ? ", " : "", fr.notes[i].midi, fr.notes[i].strength);
        }
        fprintf(f, "]");
    };
    bool firstFrame = true;
    for (size_t i = 0; i < s.size(); i++) {
        if (!det.Push(s[i])) continue;
        double t = (double) (i + 1) / rate - det.DelaySeconds();
        const PitchDetector::Frame &held = det.Held();
        fprintf(f, "%s\n[%.4f, %.1f, %d, ", firstFrame ? "" : ",", t < 0 ? 0.0 : t, Db(held.levelDb), held.main);
        notes(det.Raw());
        fprintf(f, ", ");
        notes(held);
        fprintf(f, "]");
        firstFrame = false;
    }
    fprintf(f, "\n]}\n");
    fclose(f);
    return true;
}

// What the engine is doing while it plays, as one text line per stretch of audio: the chain's LFOs (lfoA=0.5 ...),
// where each swept parameter is now (like the pedal's @eff), each envelope and its stage, and a trace of the
// loudest RMS, the envelopes and their triggers, a point every `every` blocks. Call Block() after each block.
class StatusLine {
public:
    explicit StatusLine(size_t every) : every_(every) {}

    void Block(bool last)
    {
        if (++blocks_ % every_ != 0 && !last) return;
        char num[24];
        snprintf(num, sizeof(num), "%s%.1f", lvl_.empty() ? "" : ",", Db(Engine::LevelDb()));
        lvl_ += num;
        for (int e = 0; e < Engine::EnvelopeCount(); e++) {
            snprintf(num, sizeof(num), "%s%.3f", env_[e].empty() ? "" : ",", (double) Engine::EnvValue(e));
            env_[e] += num;
            on_[e] += Engine::EnvTriggerOn(e) ? '1' : '0';
        }
    }

    // The line, and a fresh start for the next one
    std::string Line()
    {
        const int envs = Engine::EnvelopeCount();
        ModMatrix &m = Engine::Matrix();
        ParamRegistry &reg = Engine::Params();
        std::string out = "lfo";
        char buf[96];
        for (int l = 0; l < Engine::LfoCount(); l++) {
            ModSource s = (ModSource) ((int) ModSource::LfoA + l);
            snprintf(buf, sizeof(buf), " %s=%.3f", ModMatrix::SourceName(s), (double) m.SourceValue(s));
            out += buf;
        }
        for (size_t r = 0; r < m.RouteCount(); r++) {
            const Route &route = m.GetRoute(r);
            if (route.dest < 0 || route.part != RoutePart::Value || (route.mode != RouteMode::Offset && route.mode != RouteMode::Range)) continue;
            char id[48];
            reg.FullId(route.dest, id, sizeof(id));
            snprintf(buf, sizeof(buf), " %s=%g", id, (double) reg.Effective(route.dest));
            out += buf;
        }
        for (int e = 0; e < envs; e++) {
            snprintf(buf, sizeof(buf), " env%d=%.3f stage%d=%d", e + 1, (double) Engine::EnvValue(e), e + 1,
                     Engine::EnvStage(e) + (Engine::EnvTriggerOn(e) ? 4 : 0));  // Plus 4 while its trigger is on
            out += buf;
        }
        out += " trace=" + std::to_string(every_ * kBlock) + ":" + lvl_;
        for (int e = 0; e < envs; e++) out += ":" + env_[e];
        for (int e = 0; e < envs; e++) out += ":t" + on_[e];  // Each trigger: 1 on, 0 off, per point
        lvl_.clear();
        for (int e = 0; e < envs; e++) { env_[e].clear(); on_[e].clear(); }
        blocks_ = 0;
        return out;
    }

private:
    size_t      every_, blocks_ = 0;
    std::string lvl_, env_[kMaxEnvelopes], on_[kMaxEnvelopes];
};

// Scripted live rendering (DEVELOPMENT.md): commands and "run <n>" requests on stdin, audio on stdout
int Live(const Audio &audio, const std::vector<Event> &initial)
{
    for (const Event &ev : initial) Apply(ev);  // A preset line that fails is reported, not fatal
    const std::vector<float> &in = audio.samples;
    if (in.empty()) return 1;
#ifdef _WIN32
    _setmode(_fileno(stdout), _O_BINARY);  // stdout carries raw floats: no \n -> \r\n
#endif
    printf("live %.0f %zu\n", audio.sampleRate, in.size());
    fflush(stdout);

    std::vector<float> dry, wet;
    StatusLine status(4);  // A point every 1 ms at 48 kHz
    size_t pos = 0;
    uint64_t played = 0;  // Frames run so far: the controls' clock (long presses, double taps)
    char line[256];
    while (fgets(line, sizeof(line), stdin)) {
        line[strcspn(line, "\r\n")] = '\0';
        unsigned long frames;
        if (sscanf(line, "run %lu", &frames) != 1) {
            if (strcmp(line, "quit") == 0) break;
            if (line[0]) Apply({0.0, line});
            fputs("done\n", stderr);  // Marks the end of this command's output
            continue;
        }
        frames = std::min(frames, 1ul << 20);
        dry.resize(frames);
        for (size_t i = 0; i < frames; i++) {
            dry[i] = in[pos];
            pos = (pos + 1) % in.size();
        }
        wet = dry;
        for (size_t at = 0; at < frames; at += kBlock) {
            Engine::ControlUpdate((uint32_t) ((played + at) * 1000 / (uint64_t) audio.sampleRate), nullptr);
            Engine::Process(&wet[at], &wet[at], std::min(kBlock, frames - at));
            Engine::PitchUpdate();  // The chain's pitch detector, if any, in step with the audio
            status.Block(at + kBlock >= frames);
        }
        played += frames;
        fwrite(dry.data(), sizeof(float), frames, stdout);
        fwrite(wet.data(), sizeof(float), frames, stdout);
        printf("%s\n", status.Line().c_str());
        fflush(stdout);
    }
    return 0;
}

// Engine::Init, and a warning when the chain has more modules than the registry holds (the last ones, the
// envelopes first, would be missing)
void InitEngine(float sampleRate, float bpm)
{
    Engine::Init(sampleRate, bpm);
    if (Engine::DroppedModules()) {
        fprintf(stderr, "warning: %zu modules left out: the chain has too many modules or parameters\n",
                Engine::DroppedModules());
    }
}

int main(int argc, char **argv)
{
    std::vector<Event> initial, timed;
    std::vector<std::string> files;
    double len = 4.0, tail = 0.0;
    float bpm = 120.0f;
    bool list = false;
    std::string dryPath, pitchSettings, pitchOut, traceOut;
    bool pitchOfOutput = false;

    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if ((a == "--cmd" || a == "--set") && i + 1 < argc) {
            initial.push_back({0.0, (a == "--set" ? "set " : "") + std::string(argv[++i])});
        } else if (a == "--at" && i + 2 < argc) {
            timed.push_back({atof(argv[i + 1]), argv[i + 2]});
            i += 2;
        } else if (a == "--bpm" && i + 1 < argc) {
            bpm = (float) atof(argv[++i]);
        } else if (a == "--len" && i + 1 < argc) {
            len = atof(argv[++i]);
        } else if (a == "--tail" && i + 1 < argc) {
            tail = atof(argv[++i]);
        } else if (a == "--dry" && i + 1 < argc) {
            dryPath = argv[++i];
        } else if (a == "--pitch" && i + 1 < argc) {
            pitchSettings = argv[++i];
        } else if (a == "--pitch-out" && i + 1 < argc) {
            pitchOut = argv[++i];
        } else if (a == "--trace-out" && i + 1 < argc) {
            traceOut = argv[++i];
        } else if (a == "--pitch-of" && i + 1 < argc) {
            pitchOfOutput = strcmp(argv[++i], "out") == 0;
        } else if (a == "--live") {
            liveMode = true;
        } else if (a == "--list") {
            list = true;
        } else if (a.rfind("--", 0) == 0) {
            Usage();
            return 2;
        } else {
            files.push_back(a);
        }
    }

    if (list) {
        InitEngine(48000.0f, bpm);
        List();
        return 0;
    }
    if (files.empty() && !initial.empty()) {
        // No audio: just run the commands and print what they print ("--cmd list --cmd dump")
        InitEngine(48000.0f, bpm);
        for (const Event &ev : initial) {
            if (!Apply(ev)) return 1;
        }
        return 0;
    }
    if (files.size() != (liveMode ? 1u : 2u)) {
        Usage();
        return 2;
    }

    Audio audio;
    std::string error;
    if (files[0].rfind("gen:", 0) == 0) {
        if (!Generate(files[0], 48000.0f, len, audio)) return 1;
    } else if (!ReadAudio(files[0], audio, error)) {
        fprintf(stderr, "%s\n", error.c_str());
        return 1;
    }
    audio.samples.resize(audio.samples.size() + (size_t) (tail * audio.sampleRate), 0.0f);
    if (!dryPath.empty() && !WriteWav(dryPath, audio, error)) {
        fprintf(stderr, "%s\n", error.c_str());
        return 1;
    }

    if (!pitchOut.empty() && !pitchOfOutput && !DetectPitch(audio.samples, audio.sampleRate, pitchSettings, pitchOut)) {
        return 1;
    }

    InitEngine(audio.sampleRate, bpm);
    if (liveMode) return Live(audio, initial);
    for (const Event &ev : initial) {
        if (!Apply(ev)) return 1;
    }
    std::stable_sort(timed.begin(), timed.end(), [](const Event &x, const Event &y) { return x.time < y.time; });

    constexpr size_t kTraceChunk = 96 * kBlock;  // 24 ms at 48 kHz, with a point every 2 ms
    StatusLine status(8);
    std::string trace;
    size_t next = 0;
    std::vector<float> &s = audio.samples;
    for (size_t pos = 0; pos < s.size(); pos += kBlock) {
        double now = (double) pos / audio.sampleRate;
        while (next < timed.size() && timed[next].time <= now) {
            if (!Apply(timed[next++])) return 1;
        }
        Engine::ControlUpdate((uint32_t) (now * 1000.0), nullptr);  // Taps aren't timed here: use "bpm"
        size_t n = std::min(kBlock, s.size() - pos);
        Engine::Process(&s[pos], &s[pos], n);
        Engine::PitchUpdate();
        if (traceOut.empty()) continue;
        const size_t end = pos + kBlock;
        const bool last = end % kTraceChunk == 0 || end >= s.size();
        status.Block(last);
        if (last) trace += (trace.empty() ? "\n\"" : ",\n\"") + status.Line() + "\"";
    }

    if (!WriteWav(files[1], audio, error)) {
        fprintf(stderr, "%s\n", error.c_str());
        return 1;
    }
    if (!traceOut.empty()) {
        FILE *f = fopen(traceOut.c_str(), "w");
        if (!f) {
            fprintf(stderr, "can't write %s\n", traceOut.c_str());
            return 1;
        }
        fprintf(f, "{\"rate\": %.1f, \"chunk\": %zu, \"lines\": [%s\n]}\n", audio.sampleRate, kTraceChunk, trace.c_str());
        fclose(f);
    }
    if (!pitchOut.empty() && pitchOfOutput && !DetectPitch(s, audio.sampleRate, pitchSettings, pitchOut)) return 1;
    printf("%s: %.2f s at %.0f Hz through chain '%s' -> %s\n", files[0].c_str(),
           (double) s.size() / audio.sampleRate, audio.sampleRate, kChainName, files[1].c_str());
    return 0;
}
