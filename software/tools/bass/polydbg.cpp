// polydbg: which of Bass Poly Saw's bands play, every 10 ms, over a stretch of a WAV file.
//   polydbg <in.wav> <from s> <to s>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "../render/Wav.h"
#include "effects/basssynth/BassPolySaw.h"

int main(int argc, char **argv)
{
    Audio a;
    std::string err;
    if (argc < 4 || !ReadWav(argv[1], a, err)) return 1;
    static BassPolySaw fx("fx");
    fx.Init(a.sampleRate);
    size_t n;
    const ParamDesc *d = fx.Params(n);
    float p[16];
    for (size_t i = 0; i < n; i++) p[i] = d[i].def;
    Context ctx{a.sampleRate, 120.0f, 0.0f, 12};
    fx.Update(p, ctx);
    const double t0 = atof(argv[2]), t1 = atof(argv[3]);
    const size_t every = (size_t) (a.sampleRate / 100);
    for (size_t i = 0; i + 12 <= a.samples.size() && i < t1 * a.sampleRate; i += 12) {
        fx.BenchRun(&a.samples[i], 12);
        if (i >= t0 * a.sampleRate && (i / 12) % (every / 12) == 0) {
            float m[32], l[32];
            int k = fx.Playing(m, l, 32);
            printf("%.2f ", i / (double) a.sampleRate);
            for (int j = 0; j < k; j++) printf(" %.1f:%.3f", m[j], l[j]);
            printf("\n");
        }
    }
    return 0;
}
