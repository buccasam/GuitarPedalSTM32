// render: runs a WAV file through a chain on the PC, with the same code as the pedal.
//
//   render.sh <chain> [options] <in.wav | gen:...> <out.wav>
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
//   With --cmd and no files, runs the commands without audio and exits ("--cmd list --cmd dump")
//
// Generated inputs, instead of a file:
//   gen:pluck[:<Hz>]   plucked-string notes (root, 5th, octave, 5th), one every 0.5 s. Default 110 Hz
//   gen:sine[:<Hz>]    sine at -6 dBFS. Default 440 Hz
//   gen:sweep          sine sweeping 20 Hz -> 20 kHz (log) at -6 dBFS
//   gen:noise          white noise at -12 dBFS
//   gen:impulse        a single full-scale sample at the start, then silence (filter responses)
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

#include "Wav.h"
#include "app/Chain.h"
#include "app/Commands.h"
#include "app/Engine.h"
#include "lib/params/ParamText.h"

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
            "                 [--bpm <v>] [--len <s>] [--tail <s>] [--list] <in.wav | gen:pluck|sine|sweep|noise|impulse> <out.wav>\n");
}

// Commands' output: errors to stderr, results ("get", "routes", ...) to stdout, "ok" dropped
void PrintOutput(const char *text)
{
    if (strncmp(text, "err", 3) == 0) {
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
    } else {
        fprintf(stderr, "unknown generator '%s'\n", spec.c_str());
        return false;
    }
    return true;
}

}  // namespace

int main(int argc, char **argv)
{
    std::vector<Event> initial, timed;
    std::vector<std::string> files;
    double len = 4.0, tail = 0.0;
    float bpm = 120.0f;
    bool list = false;
    std::string dryPath;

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
        Engine::Init(48000.0f, bpm);
        List();
        return 0;
    }
    if (files.empty() && !initial.empty()) {
        // No audio: just run the commands and print what they print ("--cmd list --cmd dump")
        Engine::Init(48000.0f, bpm);
        for (const Event &ev : initial) {
            if (!Apply(ev)) return 1;
        }
        return 0;
    }
    if (files.size() != 2) {
        Usage();
        return 2;
    }

    Audio audio;
    std::string error;
    if (files[0].rfind("gen:", 0) == 0) {
        if (!Generate(files[0], 48000.0f, len, audio)) return 1;
    } else if (!ReadWav(files[0], audio, error)) {
        fprintf(stderr, "%s\n", error.c_str());
        return 1;
    }
    audio.samples.resize(audio.samples.size() + (size_t) (tail * audio.sampleRate), 0.0f);
    if (!dryPath.empty() && !WriteWav(dryPath, audio, error)) {
        fprintf(stderr, "%s\n", error.c_str());
        return 1;
    }

    Engine::Init(audio.sampleRate, bpm);
    for (const Event &ev : initial) {
        if (!Apply(ev)) return 1;
    }
    std::stable_sort(timed.begin(), timed.end(), [](const Event &x, const Event &y) { return x.time < y.time; });

    size_t next = 0;
    std::vector<float> &s = audio.samples;
    for (size_t pos = 0; pos < s.size(); pos += kBlock) {
        double now = (double) pos / audio.sampleRate;
        while (next < timed.size() && timed[next].time <= now) {
            if (!Apply(timed[next++])) return 1;
        }
        Engine::ControlUpdate(nullptr);  // Taps aren't timed here: use "bpm"
        size_t n = std::min(kBlock, s.size() - pos);
        Engine::Process(&s[pos], &s[pos], n);
    }

    if (!WriteWav(files[1], audio, error)) {
        fprintf(stderr, "%s\n", error.c_str());
        return 1;
    }
    printf("%s: %.2f s at %.0f Hz through chain '%s' -> %s\n", files[0].c_str(),
           (double) s.size() / audio.sampleRate, audio.sampleRate, kChainName, files[1].c_str());
    return 0;
}
