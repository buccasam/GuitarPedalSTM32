// render: runs a WAV file through a chain on the PC, with the same code as the pedal.
//
//   render.sh <chain> [options] <in.wav | gen:...> <out.wav>
//
// Options:
//   --set "<id> <value>"        set a parameter before starting ("lpf.freq 800", "flinch.div 1/8")
//   --at <seconds> "<id> <value>"  change a parameter part-way through ("--at 1.5 'flinch.hold 1'")
//   --bpm <value>               tempo (default 120). "bpm <value>" also works in --set and --at
//   --len <seconds>             length of a generated input (default 4)
//   --tail <seconds>            silence added after the input, to hear tails (default 0)
//   --list                      print the chain's parameters and exit
//
// Generated inputs, instead of a file:
//   gen:pluck[:<Hz>]   plucked-string notes (root, 5th, octave, 5th), one every 0.5 s. Default 110 Hz
//   gen:sine[:<Hz>]    sine at -6 dBFS. Default 440 Hz
//   gen:sweep          sine sweeping 20 Hz -> 20 kHz (log) at -6 dBFS
//   gen:noise          white noise at -12 dBFS
//   gen:impulse        a single full-scale sample at the start, then silence (filter responses)
//
// Audio runs in 12-frame blocks, like the pedal; parameter changes apply at block boundaries.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <string>
#include <vector>

#include "Wav.h"
#include "app/Chain.h"
#include "app/Engine.h"
#include "lib/params/ParamText.h"

namespace {

constexpr size_t kBlock = 12;

struct Event {
    double      time;
    std::string id;
    std::string value;
};

void Usage()
{
    fprintf(stderr,
            "usage: render.sh <chain> [--set \"<id> <value>\"] [--at <s> \"<id> <value>\"] [--bpm <v>]\n"
            "                 [--len <s>] [--tail <s>] [--list] <in.wav | gen:pluck|sine|sweep|noise|impulse> <out.wav>\n");
}

bool SplitPair(const std::string &text, Event &ev)
{
    size_t space = text.find(' ');
    if (space == std::string::npos) return false;
    ev.id = text.substr(0, space);
    ev.value = text.substr(text.find_first_not_of(' ', space));
    return true;
}

bool Apply(const Event &ev)
{
    float v;
    if (ev.id == "bpm") {
        if (!ParseNumber(ev.value.c_str(), &v)) return false;
        Engine::Tempo().SetBpm(v);
        return true;
    }
    ParamRegistry &reg = Engine::Params();
    int index = reg.Find(ev.id.c_str());
    if (index < 0) {
        fprintf(stderr, "unknown parameter '%s' (try --list)\n", ev.id.c_str());
        return false;
    }
    if (!ParseParamValue(reg.Desc(index), ev.value.c_str(), &v)) {
        fprintf(stderr, "bad value '%s' for %s\n", ev.value.c_str(), ev.id.c_str());
        return false;
    }
    reg.Set(index, v);
    return true;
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

    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        Event ev{};
        if (a == "--set" && i + 1 < argc && SplitPair(argv[++i], ev)) {
            initial.push_back(ev);
        } else if (a == "--at" && i + 2 < argc && SplitPair(argv[i + 2], ev)) {
            ev.time = atof(argv[i + 1]);
            timed.push_back(ev);
            i += 2;
        } else if (a == "--bpm" && i + 1 < argc) {
            bpm = (float) atof(argv[++i]);
        } else if (a == "--len" && i + 1 < argc) {
            len = atof(argv[++i]);
        } else if (a == "--tail" && i + 1 < argc) {
            tail = atof(argv[++i]);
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
