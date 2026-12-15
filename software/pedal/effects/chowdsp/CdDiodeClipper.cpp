#include "effects/chowdsp/CdDiodeClipper.h"

#include "chowdsp_wdf/chowdsp_wdf.h"

namespace {

const char *const kDiodeLabels[] = {"silicon", "germanium", "LED"};
enum { kDrive, kTone, kDiode, kLevel };
const ParamDesc kParams[] = {
    {"drive", "Drive", 0.0f, 60.0f, 30.0f, "dB", Curve::Linear},
    {"tone", "Tone", 200.0f, 20000.0f, 5000.0f, "Hz", Curve::Log},
    {"diode", "Diode", 0.0f, 2.0f, 0.0f, "", Curve::Stepped, kDiodeLabels},
    {"level", "Level", -36.0f, 12.0f, -10.0f, "dB", Curve::Linear},
};

constexpr float kFarads = 47e-9f;

// Saturation current and ideality: about a 1N4148, a germanium diode and a red LED
struct Diode { float current, ideality; };
const Diode kDiodes[] = {{2.52e-9f, 1.75f}, {200e-9f, 1.2f}, {9.4e-18f, 1.9f}};

struct Circuit {
    chowdsp::wdft::ResistiveVoltageSourceT<float> source{4700.0f};
    chowdsp::wdft::CapacitorT<float> capacitor{kFarads};
    chowdsp::wdft::WDFParallelT<float, decltype(source), decltype(capacitor)> parallel{source, capacitor};
    chowdsp::wdft::DiodePairT<float, decltype(parallel)> diodes{parallel, 2.52e-9f};
};

}  // namespace

const ParamDesc *CdDiodeClipper::Params(size_t &count) const
{
    count = sizeof(kParams) / sizeof(kParams[0]);
    return kParams;
}

void CdDiodeClipper::Init(float sampleRate)
{
    circuit_.Renew<Circuit>().capacitor.prepare(sampleRate);
    tone_ = 0.0f;
    diode_ = -1.0f;
}

void CdDiodeClipper::Update(const float *p, const Context &)
{
    Circuit &c = circuit_.As<Circuit>();
    if (p[kTone] != tone_) {
        tone_ = p[kTone];
        c.source.setResistanceValue(1.0f / (6.2831853f * tone_ * kFarads));
    }
    if (p[kDiode] != diode_) {
        diode_ = p[kDiode];
        const Diode &d = kDiodes[(int) diode_];
        c.diodes.setDiodeParameters(d.current, 0.02585f, d.ideality);
    }
    in_ = drive_(p[kDrive]);
    out_ = level_(p[kLevel]);
}

void CdDiodeClipper::Process(float *buf, size_t frames)
{
    Circuit &c = circuit_.As<Circuit>();
    for (size_t i = 0; i < frames; i++) {
        c.source.setVoltage(in_ * buf[i]);
        c.diodes.incident(c.parallel.reflected());
        c.parallel.incident(c.diodes.reflected());
        buf[i] = out_ * chowdsp::wdft::voltage<float>(c.capacitor);
    }
}
