#include "lib/Module.h"

namespace {

const ParamDesc kEffectCommon[] = {
    {"on",  "On",  0.0f, 1.0f, 1.0f, "", Curve::Stepped},
    {"mix", "Mix", 0.0f, 1.0f, 1.0f, "", Curve::Linear},
};

// Run() works in chunks of at most this many frames (the size of its dry copy). A change of on or
// mix fades over one Run() call: one block, 250 us on the pedal. That's enough to avoid a click; the
// mod matrix will add proper smoothing later.
constexpr size_t kChunk = kMaxBlockFrames;

}  // namespace

const ParamDesc *Effect::CommonParams(size_t &count) const
{
    count = sizeof(kEffectCommon) / sizeof(kEffectCommon[0]);
    return kEffectCommon;
}

void Effect::UpdateCommon(const float *params)
{
    bool on = params[0] >= 0.5f;
    target_ = on ? params[1] : 0.0f;
    if (!primed_) {
        wet_ = target_;
        primed_ = true;
    }
}

void Effect::Run(float *buf, size_t frames)
{
    while (frames > 0) {
        size_t n = frames < kChunk ? frames : kChunk;

        float start = wet_;
        float end = target_;
        if (start == 0.0f && end == 0.0f) {
            // Off: leave the dry signal alone and skip the work
        } else if (start == 1.0f && end == 1.0f) {
            Process(buf, n);  // Fully wet: no dry copy needed
        } else {
            float dry[kChunk];
            for (size_t i = 0; i < n; i++) dry[i] = buf[i];
            Process(buf, n);
            // Ramp the wet amount linearly across the block
            float step = (end - start) / (float) n;
            float w = start;
            for (size_t i = 0; i < n; i++) {
                w += step;
                buf[i] = dry[i] + (buf[i] - dry[i]) * w;
            }
        }
        wet_ = end;

        buf += n;
        frames -= n;
    }
}
