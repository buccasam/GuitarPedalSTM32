#include "effects/teensy/TyFreeverb.h"

#include <cstring>

namespace {

enum { kSize, kDamping };
const ParamDesc kParams[] = {
    {"size", "Size", 0.0f, 1.0f, 0.6f, "", Curve::Linear},
    {"damping", "Damping", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
};

constexpr float kIn = 0.03f;  // The combs add up
// Samples at 48 kHz: the original's, for 44.1 kHz, made longer to match
constexpr size_t kLength[] = {1215, 1293, 1390, 1476, 1548, 1623, 1695, 1760, 605, 480, 371, 245};

}  // namespace

const ParamDesc *TyFreeverb::Params(size_t &count) const
{
    count = sizeof(kParams) / sizeof(kParams[0]);
    return kParams;
}

void TyFreeverb::Init(float)
{
    memset(mem_, 0, sizeof(mem_));
    memset(at_, 0, sizeof(at_));
    memset(low_, 0, sizeof(low_));
}

void TyFreeverb::Update(const float *p, const Context &)
{
    feedback_ = 0.7f + 0.28f * p[kSize];
    damp_ = 0.4f * p[kDamping];
}

void TyFreeverb::Process(float *buf, size_t frames)
{
    for (size_t i = 0; i < frames; i++) {
        const float in = kIn * buf[i];
        float *line = mem_, y = 0.0f;
        for (int c = 0; c < kCombs; c++) {
            float &x = line[at_[c]];
            y += x;
            low_[c] += (1.0f - damp_) * (x - low_[c]);
            x = in + feedback_ * low_[c];
            if (++at_[c] == kLength[c]) at_[c] = 0;
            line += kLength[c];
        }
        for (int a = kCombs; a < kCombs + kAllpasses; a++) {
            float &x = line[at_[a]];
            const float was = x;
            x = y + 0.5f * was;
            y = was - y;
            if (++at_[a] == kLength[a]) at_[a] = 0;
            line += kLength[a];
        }
        buf[i] = y;
    }
}
