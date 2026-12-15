#include "effects/daisysp/DsLadder.h"

#include "lib/Renew.h"

namespace {

const char *const kModeLabels[] = {"LP24", "LP12", "BP24", "BP12", "HP24", "HP12"};
enum { kMode, kFreq, kRes, kDrive, kBody };
const ParamDesc kParams[] = {
    {"mode", "Mode", 0.0f, 5.0f, 0.0f, "", Curve::Stepped, kModeLabels},
    {"freq", "Freq", 20.0f, 16000.0f, 1200.0f, "Hz", Curve::Log},
    {"res", "Resonance", 0.0f, 1.8f, 0.4f, "", Curve::Linear},
    {"drive", "Drive", 0.0f, 4.0f, 1.0f, "", Curve::Linear},
    {"body", "Body", 0.0f, 0.5f, 0.25f, "", Curve::Linear},
};

}  // namespace

const ParamDesc *DsLadder::Params(size_t &count) const
{
    count = sizeof(kParams) / sizeof(kParams[0]);
    return kParams;
}

void DsLadder::Init(float sampleRate)
{
    Renew(fx_);
    fx_.Init(sampleRate);
}

void DsLadder::Update(const float *p, const Context &)
{
    fx_.SetFilterMode((daisysp::LadderFilter::FilterMode) (int) p[kMode]);
    fx_.SetPassbandGain(p[kBody]);  // Before the drive, which it scales
    fx_.SetInputDrive(p[kDrive]);
    fx_.SetRes(p[kRes]);
    fx_.SetFreq(p[kFreq]);
}

void DsLadder::Process(float *buf, size_t frames)
{
    fx_.ProcessBlock(buf, frames);
}
