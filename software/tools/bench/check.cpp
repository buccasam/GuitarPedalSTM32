// bench-all --check: does every module behave? Plays plucked notes, then silence, through each at its defaults, with each
// parameter at its min and its max, and with all of them. Prints each module's level at its defaults (the input's is
// 0.07) and its loudest peak, with where, and flags:
//   NAN     not a number, or infinite
//   LOUD    over +24 dB of full scale: a gain at its max can be, a runaway feedback is
//   SILENT  no sound at the defaults
//   DC      a constant offset at the defaults
//   REPEAT  sounds different after a second Init(): Init doesn't clear everything
#include "check.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "app/Chain.h"
#include "platform/AudioIO.h"

namespace {

struct Result {
    float peak = 0.0f, rms = 0.0f, mean = 0.0f;
    bool  nan = false;
    std::vector<float> out;
};

constexpr size_t kNote = 12000, kTotal = 72000;
constexpr float  kLoud = 16.0f, kSilent = 1e-4f, kDc = 0.02f, kRepeat = 1e-3f;

const std::vector<float> &Notes()
{
    static std::vector<float> notes;
    if (!notes.empty()) return notes;
    static const float kHz[] = {110.0f, 164.8f, 220.0f};
    notes.resize(kTotal);
    for (size_t t = 0; t < 3 * kNote; t++) {
        float s = (float) (t % kNote) / kSampleRate;
        for (int h = 1; h <= 6; h++) notes[t] += sinf(6.2831853f * kHz[t / kNote] * (float) h * s) / (float) h;
        notes[t] *= 0.25f * expf(-5.0f * s);
    }
    return notes;
}

Result RunModule(Module &m, const std::vector<float> &params)
{
    Result r;
    r.out = Notes();
    m.Init(kSampleRate);
    size_t nc;
    m.CommonParams(nc);
    const float common[2] = {1.0f, 1.0f};
    double sum = 0.0, sumSq = 0.0;
    for (size_t at = 0; at < kTotal; at += kBlockFrames) {
        float *buf = r.out.data() + at;
        Context ctx{kSampleRate, 120.0f, fmodf((float) (at + kBlockFrames) / kSampleRate * 2.0f, 1.0f), kBlockFrames};
        m.Update(params.data(), ctx);
        if (nc >= 2) m.UpdateCommon(common);
        m.BenchRun(buf, kBlockFrames);
        for (size_t i = 0; i < kBlockFrames; i++) {
            if (!std::isfinite(buf[i])) { r.nan = true; buf[i] = 0.0f; }
            r.peak = fmaxf(r.peak, fabsf(buf[i]));
            sum += buf[i];
            sumSq += (double) buf[i] * buf[i];
        }
    }
    r.mean = (float) (sum / kTotal);
    r.rms = (float) sqrt(sumSq / kTotal);
    return r;
}

// True if it's fine
bool CheckModule(Module &m)
{
    size_t n;
    const ParamDesc *desc = m.Params(n);
    std::vector<float> params(n + 1);
    for (size_t p = 0; p < n; p++) params[p] = desc[p].def;
    const std::vector<float> defaults = params;
    const Result first = RunModule(m, params);

    float peak = first.peak;
    bool  nan = first.nan;
    const char *at = "defaults", *side = "";
    auto run = [&](const char *id, const char *end) {
        Result r = RunModule(m, params);
        if (!nan && (r.nan || r.peak > peak)) { at = id; side = end; }
        nan = nan || r.nan;
        peak = fmaxf(peak, r.peak);
    };
    for (size_t p = 0; p < n; p++) {
        params[p] = desc[p].min;
        run(desc[p].id, " min");
        params[p] = desc[p].max;
        run(desc[p].id, " max");
        params[p] = desc[p].def;
    }
    for (size_t p = 0; p < n; p++) params[p] = desc[p].min;
    run("all", " min");
    for (size_t p = 0; p < n; p++) params[p] = desc[p].max;
    run("all", " max");

    const Result again = RunModule(m, defaults);
    float diff = 0.0f;
    for (size_t k = 0; k < kTotal; k++) diff = fmaxf(diff, fabsf(first.out[k] - again.out[k]));

    const bool loud = peak > kLoud, silent = first.rms < kSilent, dc = fabsf(first.mean) > kDc, repeat = diff > kRepeat;
    printf("check %s rms %.4f peak %.2f (%s%s)%s%s%s%s%s\n", m.Name(), (double) first.rms, (double) peak, at, side,
           nan ? " NAN" : "", loud ? " LOUD" : "", silent ? " SILENT" : "", dc ? " DC" : "", repeat ? " REPEAT" : "");
    fflush(stdout);
    return !(nan || loud || silent || dc || repeat);
}

}  // namespace

int Play_Module(const char *name, const char *inPath, const char *outPath, int nSet, char **set)
{
    size_t count;
    Module *const *modules = Chain_Modules(count);
    FILE *in = fopen(inPath, "rb"), *out = fopen(outPath, "wb");
    for (size_t i = 0; in && out && i < count; i++) {
        Module &m = *modules[i];
        if (strcmp(m.Name(), name) != 0) continue;
        size_t n, nc;
        const ParamDesc *desc = m.Params(n);
        std::vector<float> params(n + 1);
        for (size_t p = 0; p < n; p++) params[p] = desc[p].def;
        for (int s = 0; s < nSet; s++) {  // key=value
            const char *eq = strchr(set[s], '=');
            bool found = false;
            for (size_t p = 0; eq && p < n; p++) {
                if (strncmp(desc[p].id, set[s], (size_t) (eq - set[s])) != 0 || desc[p].id[eq - set[s]]) continue;
                params[p] = (float) atof(eq + 1);
                found = true;
            }
            if (!found) { fprintf(stderr, "%s has no setting %s\n", name, set[s]); return 1; }
        }
        m.CommonParams(nc);
        const float common[2] = {1.0f, 1.0f};
        m.Init(kSampleRate);
        float buf[kBlockFrames];
        for (size_t at = 0; fread(buf, sizeof(float), kBlockFrames, in) == kBlockFrames; at += kBlockFrames) {
            Context ctx{kSampleRate, 120.0f, fmodf((float) (at + kBlockFrames) / kSampleRate * 2.0f, 1.0f), kBlockFrames};
            m.Update(params.data(), ctx);
            if (nc >= 2) m.UpdateCommon(common);
            m.BenchRun(buf, kBlockFrames);
            fwrite(buf, sizeof(float), kBlockFrames, out);
        }
        fclose(in);
        fclose(out);
        return 0;
    }
    fprintf(stderr, "can't play %s\n", name);
    return 1;
}

int Check_Modules(int nNames, char **names)
{
    size_t count;
    Module *const *modules = Chain_Modules(count);
    int bad = 0;
    for (size_t i = 0; i < count; i++) {
        bool wanted = nNames == 0;
        for (int a = 0; a < nNames; a++) wanted = wanted || strcmp(names[a], modules[i]->Name()) == 0;
        float none[1];
        if (wanted && modules[i]->BenchRun(none, 0) && !CheckModule(*modules[i])) bad++;
    }
    return bad;
}
