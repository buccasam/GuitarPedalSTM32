#include "effects/daisyseedprojects/BkPolyOctave.h"

#include <cmath>
#include <cstring>

namespace {

enum { kUp, kDown, kDown2, kDry };
const ParamDesc kParams[] = {
    {"up", "Octave up", 0.0f, 1.0f, 0.3f, "", Curve::Linear},
    {"down", "Octave down", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"down2", "2 octaves down", 0.0f, 1.0f, 0.0f, "", Curve::Linear},
    {"dry", "Dry", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
};

// The resampling filters, newest sample first
const float kThird[21] = {
    6.617747e-05f, 0.0009613902f, 0.003835091f, 0.01049653f, 0.02272704f, 0.04146439f, 0.06591039f, 0.09309985f,
    0.1182918f, 0.1362059f, 0.1427001f, 0.1362059f, 0.1182918f, 0.09309985f, 0.06591039f, 0.04146439f, 0.02272704f,
    0.01049653f, 0.003835091f, 0.0009613902f, 6.617747e-05f,
};
const float kHalve[15] = {
    -0.00299995f, 0.0f, 0.01858487f, 0.0f, -0.06984829f, 0.0f, 0.3042166f, 0.5f, 0.3042166f, 0.0f, -0.06984829f,
    0.0f, 0.01858487f, 0.0f, -0.00299995f,
};
const float kUp1a[25] = {
    -0.00285362f, -0.04032673f, -0.0361346f, 0.03352205f, -0.03144222f, 0.03258338f, -0.03538415f, 0.03881187f,
    -0.04220449f, 0.04512882f, -0.04736996f, 0.0488319f, 0.9507771f, 0.0488319f, -0.04736996f, 0.04512882f,
    -0.04220449f, 0.03881187f, -0.03538415f, 0.03258338f, -0.03144222f, 0.03352205f, -0.0361346f, -0.04032673f,
    -0.00285362f,
};
const float kUp1b[24] = {
    -0.01596186f, -0.05612874f, 0.01102603f, 0.003198796f, -0.01108582f, 0.01951384f, -0.03086028f, 0.04707994f,
    -0.07155909f, 0.1129221f, -0.2033123f, 0.6336728f, 0.6336728f, -0.2033123f, 0.1129221f, -0.07155909f,
    0.04707994f, -0.03086028f, 0.01951384f, -0.01108582f, 0.003198796f, 0.01102603f, -0.05612874f, -0.01596186f,
};
const float kUp2a[11] = {
    0.0003644061f, 0.000582126f, -0.04324402f, -0.1031004f, 0.1360423f, 0.5503467f, 0.4407092f, 0.009420001f,
    -0.09801301f, -0.01962718f, 0.001762425f,
};
const float kUp2b[11] = {
    0.001112114f, -0.005449383f, -0.07276547f, -0.07096958f, 0.2904592f, 0.5905416f, 0.2904592f, -0.07096958f,
    -0.07276547f, -0.005449383f, 0.001112114f,
};
const float kUp2c[11] = {
    0.001762425f, -0.01962718f, -0.09801301f, 0.009420001f, 0.4407092f, 0.5503467f, 0.1360423f, -0.1031004f,
    -0.04324402f, 0.000582126f, 0.0003644061f,
};

template <size_t N>
void Push(float (&line)[N], float x)
{
    memmove(line + 1, line, (N - 1) * sizeof(float));
    line[0] = x;
}

template <size_t N, size_t kLine>
float Fir(const float (&taps)[N], const float (&line)[kLine])
{
    float y = 0.0f;
    for (size_t i = 0; i < N; i++) y += taps[i] * line[i];
    return y;
}

}  // namespace

const ParamDesc *BkPolyOctave::Params(size_t &count) const
{
    count = sizeof(kParams) / sizeof(kParams[0]);
    return kParams;
}

void BkPolyOctave::Init(float sampleRate)
{
    const double rate = (double) sampleRate / kRatio, pi = 3.14159265358979;
    auto centre = [](int n) { return 480.0 * pow(2.0, 0.027 * n) - 420.0; };
    for (int n = 0; n < kBands; n++) {
        const double below = centre(n) - centre(n - 1), above = centre(n + 1) - centre(n);
        const double w0 = pi * (2.0 * above * below / (above + below)) / rate;  // A low-pass half as wide as the band...
        const double a0 = 1.0 + sqrt(0.5) * sin(w0), g = (1.0 - cos(w0)) / (2.0 * a0);
        const double c1 = -2.0 * cos(w0) / a0, c2 = (1.0 - sqrt(0.5) * sin(w0)) / a0;
        const double w1 = 2.0 * pi * centre(n) / rate;                          // ...turned up to its middle
        const double cos1 = cos(w1), sin1 = sin(w1), cos2 = cos(2.0 * w1), sin2 = sin(2.0 * w1);
        Band b = {};
        b.d0 = (float) g;
        b.d1r = (float) (2.0 * g * cos1);
        b.d1i = (float) (2.0 * g * sin1);
        b.d2r = (float) (g * cos2);
        b.d2i = (float) (g * sin2);
        b.c1r = (float) (c1 * cos1);
        b.c1i = (float) (c1 * sin1);
        b.c2r = (float) (c2 * cos2);
        b.c2i = (float) (c2 * sin2);
        b.sign1 = b.sign2 = 1.0f;
        bands_[n] = b;
    }
    shelf_[0].SetEq(EqType::HighShelf, 140.0f, -11.0f, 0.707f, sampleRate);
    shelf_[1].SetEq(EqType::LowShelf, 160.0f, 5.0f, 0.707f, sampleRate);
    for (Biquad &s : shelf_) s.Reset();
    memset(in_, 0, sizeof(in_));
    memset(out_, 0, sizeof(out_));
    memset(lineDown1_, 0, sizeof(lineDown1_));
    memset(lineDown2_, 0, sizeof(lineDown2_));
    memset(lineUp1_, 0, sizeof(lineUp1_));
    memset(lineUp2_, 0, sizeof(lineUp2_));
    n_ = 0;
}

void BkPolyOctave::Update(const float *p, const Context &)
{
    up_ = 4.0f * p[kUp];
    down_ = 4.0f * p[kDown];
    downTwo_ = 4.0f * p[kDown2];
    dry_ = p[kDry];
}

void BkPolyOctave::Process(float *buf, size_t frames)
{
    for (size_t i = 0; i < frames; i++) {
        in_[n_] = buf[i];
        buf[i] = out_[n_];
        if (++n_ == kRatio) {
            n_ = 0;
            Step();
        }
    }
}

float BkPolyOctave::Octaves(float x)
{
    float up = 0.0f, down = 0.0f, downTwo = 0.0f;
    for (Band &b : bands_) {
        const float r = b.s2r + b.d0 * x, i = b.s2i;
        b.s2r = b.s1r + b.d1r * x - (b.c1r * r - b.c1i * i);
        b.s2i = b.s1i + b.d1i * x - (b.c1r * i + b.c1i * r);
        b.s1r = b.d2r * x - (b.c2r * r - b.c2i * i);
        b.s1i = b.d2i * x - (b.c2r * i + b.c2i * r);
        if (r < 0.0f && (i < 0.0f) != (b.yi < 0.0f)) b.sign1 = -b.sign1;  // Half the angle jumps here: turn it over
        b.yi = i;

        const float inv = 1.0f / sqrtf(r * r + i * i + 1e-20f);
        up += (r * r - i * i) * inv;

        // Half the angle: its cos and sin, from the half-angle formulas
        float h = 0.5f * r * inv;
        float c = sqrtf(fmaxf(0.0f, 0.5f + h)), d = sqrtf(fmaxf(0.0f, 0.5f - h));
        if (i < 0.0f) d = -d;
        const float dr = b.sign1 * (r * c + i * d), di = b.sign1 * (i * c - r * d);
        down += dr;
        if (dr < 0.0f && (di < 0.0f) != (b.downi < 0.0f)) b.sign2 = -b.sign2;
        b.downi = di;

        h = 0.5f * dr * inv;  // Same length as before
        c = sqrtf(fmaxf(0.0f, 0.5f + h));
        d = sqrtf(fmaxf(0.0f, 0.5f - h));
        if (di < 0.0f) d = -d;
        downTwo += b.sign2 * (dr * c + di * d);
    }
    return up_ * up + down_ * down + downTwo_ * downTwo;
}

// Six samples: down to one, through the bands, and back up
void BkPolyOctave::Step()
{
    for (int half = 0; half < 2; half++) {
        for (int k = 0; k < 3; k++) Push(lineDown1_, in_[3 * half + k]);
        Push(lineDown2_, Fir(kThird, lineDown1_));
    }
    Push(lineUp1_, Octaves(Fir(kHalve, lineDown2_)));
    for (int half = 0; half < 2; half++) {
        Push(lineUp2_, half ? Fir(kUp1b, lineUp1_) : Fir(kUp1a, lineUp1_));
        out_[3 * half] = Fir(kUp2a, lineUp2_);
        out_[3 * half + 1] = Fir(kUp2b, lineUp2_);
        out_[3 * half + 2] = Fir(kUp2c, lineUp2_);
    }
    for (int k = 0; k < kRatio; k++) out_[k] = shelf_[1].Process(shelf_[0].Process(out_[k])) + dry_ * in_[k];
}
