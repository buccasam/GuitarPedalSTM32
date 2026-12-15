#include "effects/chowdsp/CdKlon.h"

#include <algorithm>
#include <cmath>

#include "chowdsp_wdf/chowdsp_wdf.h"

namespace {

enum { kGain, kTreble, kLevel };
const ParamDesc kParams[] = {
    {"gain", "Gain", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"treble", "Treble", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"level", "Level", -24.0f, 24.0f, 0.0f, "dB", Curve::Linear},
};

using namespace chowdsp::wdft;
using Resistor = ResistorT<float>;
using Capacitor = CapacitorT<float>;
using VoltageSource = ResistiveVoltageSourceT<float>;
template <typename A, typename B> using Series = WDFSeriesT<float, A, B>;
template <typename A, typename B> using Parallel = WDFParallelT<float, A, B>;

// A linear stage: its analog transfer function, (b0 s^2 + b1 s + b2) / (a0 s^2 + a1 s + a2), made digital
struct Stage {
    float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f, z1 = 0.0f, z2 = 0.0f;

    // First order: (b0 s + b1) / (a0 s + a1). k: the bilinear transform's constant, 2 x the sample rate unwarped
    void Set(float b0s, float b1s, float a0s, float a1s, float k)
    {
        const float a0 = a0s * k + a1s;
        b0 = (b0s * k + b1s) / a0;
        b1 = (-b0s * k + b1s) / a0;
        a1 = (-a0s * k + a1s) / a0;
        b2 = a2 = 0.0f;
    }
    void Set2(float b0s, float b1s, float b2s, float a0s, float a1s, float a2s, float k)
    {
        const float kk = k * k, a0 = a0s * kk + a1s * k + a2s;
        b0 = (b0s * kk + b1s * k + b2s) / a0;
        b1 = 2.0f * (b2s - b0s * kk) / a0;
        b2 = (b0s * kk - b1s * k + b2s) / a0;
        a1 = 2.0f * (a2s - a0s * kk) / a0;
        a2 = (a0s * kk - a1s * k + a2s) / a0;
    }
    float Process(float x)
    {
        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
};

// The parts are named as on the schematic. Voltages are around the circuit's 4.5 V bias

// Ahead of the gain stage: to it (pot and R6's voltage), and the first clean path (the current through R7)
struct PreAmp {
    Capacitor c3{0.1e-6f}, c5{68e-9f}, c16{1e-6f};
    Resistor r6{10e3f}, r7{1500.0f};
    VoltageSource gainPot{50e3f}, r19{15e3f};
    Parallel<Capacitor, Resistor> p1{c5, r6};
    Series<decltype(p1), VoltageSource> s1{p1, gainPot};
    Parallel<VoltageSource, Capacitor> p2{r19, c16};
    Series<decltype(p2), Resistor> s2{p2, r7};
    Parallel<decltype(s1), decltype(s2)> p3{s1, s2};
    Series<decltype(p3), Capacitor> s3{p3, c3};
    PolarityInverterT<float, decltype(s3)> i1{s3};
    IdealVoltageSourceT<float, decltype(i1)> in{i1};

    float Process(float x, float &clean)
    {
        in.setVoltage(x);
        in.incident(i1.reflected());
        i1.incident(in.reflected());
        clean = current<float>(r19);
        return voltage<float>(gainPot) + voltage<float>(r6);
    }
};

// The two germanium diodes, and the current that gets past them
struct Clipper {
    VoltageSource in;
    Capacitor c9{1e-6f}, c10{1e-6f};
    Resistor r13{1000.0f};
    VoltageSource out{47e3f};
    PolarityInverterT<float, VoltageSource> i1{in};
    Series<decltype(i1), Capacitor> s1{i1, c9};
    Series<decltype(s1), Resistor> s2{s1, r13};
    Series<Capacitor, VoltageSource> s3{c10, out};
    Parallel<decltype(s2), decltype(s3)> p1{s2, s3};
    DiodePairT<float, decltype(p1)> diodes{p1, 15e-6f, 0.02585f};

    float Process(float x)
    {
        in.setVoltage(x);
        diodes.incident(p1.reflected());
        p1.incident(diodes.reflected());
        return current<float>(c10);
    }
};

// The second clean path, which the gain pot's other half turns down
struct FeedForward {
    Capacitor c4{68e-9f}, c6{390e-9f}, c11{2.2e-9f}, c12{27e-9f};
    Resistor r5{5100.0f}, r8{1500.0f}, r9{1000.0f}, potTop{50e3f}, potBottom{50e3f}, r15{22e3f}, r16{47e3f}, r17{27e3f}, r18{12e3f};
    VoltageSource bias;
    Series<Capacitor, Resistor> s1{c12, r18};
    Parallel<decltype(s1), Resistor> p1{s1, r17};
    Series<Capacitor, Resistor> s2{c11, r15};
    Series<decltype(s2), Resistor> s3{s2, r16};
    Parallel<decltype(s3), decltype(p1)> p2{s3, p1};
    Parallel<decltype(p2), Resistor> p3{p2, potBottom};
    Series<decltype(p3), Resistor> s4{p3, potTop};
    Series<Capacitor, Resistor> s5{c6, r9};
    Parallel<decltype(s4), decltype(s5)> p4{s4, s5};
    Parallel<decltype(p4), Resistor> p5{p4, r8};
    Series<decltype(p5), VoltageSource> s6{p5, bias};
    Parallel<Resistor, Capacitor> p6{r5, c4};
    Series<decltype(p6), decltype(s6)> s7{p6, s6};
    PolarityInverterT<float, decltype(s7)> i1{s7};
    IdealVoltageSourceT<float, decltype(i1)> in{i1};

    float Process(float x)
    {
        in.setVoltage(x);
        in.incident(i1.reflected());
        i1.incident(in.reflected());
        return current<float>(r16);
    }
};

struct Circuit {
    Stage input, amp, summing, tone, output;
    PreAmp preAmp;
    Clipper clipper;
    FeedForward feedForward;

    void Prepare(float sampleRate)
    {
        const float k = 2.0f * sampleRate;
        input.Set(0.1e-6f * 1e6f, 0.0f, 0.1e-6f * (10e3f + 1e6f), 1.0f, k);
        summing.Set(0.0f, 392e3f, 820e-12f * 392e3f, 1.0f, k);
        output.Set(4.7e-6f * 10e3f, 0.0f, 4.7e-6f * 10560.0f, 1.0f, k);  // The volume pot all the way up
        for (Capacitor *c : {&preAmp.c3, &preAmp.c5, &preAmp.c16, &clipper.c9, &clipper.c10, &feedForward.c4, &feedForward.c6,
                             &feedForward.c11, &feedForward.c12})
            c->prepare(sampleRate);
    }

    void SetGain(float gain, float sampleRate)
    {
        preAmp.gainPot.setResistanceValue(std::max(gain * 100e3f, 1.0f));
        feedForward.potTop.setResistanceValue(std::max(gain * 100e3f, 1.0f));
        feedForward.potBottom.setResistanceValue(std::max((1.0f - gain) * 100e3f, 1.0f));

        const float r10 = (1.0f - gain) * 100e3f + 2000.0f, c7 = 82e-9f, c8 = 390e-12f, r11 = 15e3f, r12 = 422e3f;
        const float a0 = c7 * c8 * r10 * r11 * r12, a1 = c7 * r10 * r11 + c8 * r12 * (r10 + r11), a2 = r10 + r11;
        amp.Set2(a0, c7 * r11 * r12 + a1, r12 + a2, a0, a1, a2, 2.0f * sampleRate);
    }

    void SetTreble(float treble, float sampleRate)
    {
        const float c = 3.9e-9f, g1 = 1.0f / 100e3f, g2 = 1.0f / (1.8e3f + (1.0f - treble) * 10e3f);
        const float g3 = 1.0f / (4.7e3f + treble * 10e3f), g4 = 1.0f / 100e3f;
        const float wc = g1 / c;  // Warped so the corner stays where it is
        tone.Set(c * (g1 + g2), g1 * (g2 + g3), c * (g3 - g4), g4 * (g2 + g3), wc / tanf(wc / (2.0f * sampleRate)));
    }

    float Process(float x)
    {
        x = input.Process(x);
        float clean1;
        const float rails = amp.Process(preAmp.Process(x, clean1));
        const float clipped = clipper.Process(std::clamp(rails, -4.5f, 4.5f));  // The op-amp's supply
        const float sum = summing.Process(clean1 + clipped + feedForward.Process(x));
        return output.Process(tone.Process(std::clamp(sum, -13.0f, 13.0f)));
    }
};

}  // namespace

const ParamDesc *CdKlon::Params(size_t &count) const
{
    count = sizeof(kParams) / sizeof(kParams[0]);
    return kParams;
}

void CdKlon::Init(float sampleRate)
{
    sampleRate_ = sampleRate;
    circuit_.Renew<Circuit>().Prepare(sampleRate);
    gain_ = treble_ = -1.0f;
}

void CdKlon::Update(const float *p, const Context &)
{
    Circuit &c = circuit_.As<Circuit>();
    if (p[kGain] != gain_) {
        gain_ = p[kGain];
        c.SetGain(gain_, sampleRate_);
    }
    if (p[kTreble] != treble_) {
        treble_ = p[kTreble];
        c.SetTreble(treble_, sampleRate_);
    }
    out_ = -0.35f * level_(p[kLevel]);  // From the circuit's volts, upside down: this way up, mix can blend the guitar in
}

void CdKlon::Process(float *buf, size_t frames)
{
    Circuit &c = circuit_.As<Circuit>();
    for (size_t i = 0; i < frames; i++) buf[i] = out_ * c.Process(buf[i]);
}
