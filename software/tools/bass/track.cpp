// track: runs a pitch tracker over a WAV file and writes what it reports every millisecond, for eval_track.py.
//
//   track <in.wav> <out.txt> [name=value ...]
//
// Settings: low, high (Hz), span, minspan (ms), clarity, pick, gate (dB), onset (dB), settle, steady, hold, change
// (ms), keep:
// BassTrackerConfig's fields.
// Output: a line per ms: "<seconds> <held midi or -1> <raw midi or -1> <clarity> <1 if a pluck was detected in that
// ms>", the time being when the pedal would have the answer.
// Built by eval_track.py (g++ -O2, with the pedal's Biquad and the render tool's Wav reader).
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "../render/Wav.h"
#include "lib/pitch/BassTracker.h"

int main(int argc, char **argv)
{
    if (argc < 3) {
        fprintf(stderr, "usage: track <in.wav> <out.txt> [name=value ...]\n");
        return 2;
    }
    BassTrackerConfig cfg;
    for (int i = 3; i < argc; i++) {
        const char *eq = strchr(argv[i], '=');
        if (!eq) continue;
        std::string k(argv[i], eq - argv[i]);
        float v = (float) atof(eq + 1);
        if (k == "low") cfg.lowHz = v;
        else if (k == "high") cfg.highHz = v;
        else if (k == "span") cfg.span = v;
        else if (k == "minspan") cfg.minSpanMs = v;
        else if (k == "clarity") cfg.clarity = v;
        else if (k == "pick") cfg.pick = v;
        else if (k == "gate") cfg.gateDb = v;
        else if (k == "onset") cfg.onsetDb = v;
        else if (k == "settle") cfg.settleMs = v;
        else if (k == "steady") cfg.steadyMs = v;
        else if (k == "hold") cfg.holdMs = v;
        else if (k == "change") cfg.changeMs = v;
        else if (k == "keep") cfg.keep = v;
        else {
            fprintf(stderr, "unknown setting %s\n", k.c_str());
            return 2;
        }
    }
    Audio a;
    std::string err;
    if (!ReadWav(argv[1], a, err)) {
        fprintf(stderr, "%s\n", err.c_str());
        return 1;
    }
    static BassTracker tr;
    tr.Init(a.sampleRate, cfg);
    FILE *f = fopen(argv[2], "w");
    const size_t every = (size_t) (a.sampleRate / 1000.0f);
    bool onset = false;
    for (size_t i = 0; i < a.samples.size(); i++) {
        tr.Push(a.samples[i]);
        onset = onset || tr.Onset();
        if ((i + 1) % every == 0) {
            fprintf(f, "%.4f %.3f %.3f %.3f %d\n", (double) (i + 1) / a.sampleRate, tr.Midi(), tr.Raw(), tr.Clarity(), onset);
            onset = false;
        }
    }
    fclose(f);
    return 0;
}
