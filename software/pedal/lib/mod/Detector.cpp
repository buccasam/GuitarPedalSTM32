#include "lib/mod/Detector.h"

void Detector::Init()
{
    for (float &s : ring_) s = 0.0f;
    start_ = at_ = 0;
}

void Detector::Process(const float *in, size_t frames)
{
    start_ = at_;
    for (size_t n = 0; n < frames; n++) {
        float x = in[n];
        float i = x, q = qDelay_;
        qDelay_ = x;
        for (Allpass &a : pathI_) i = a.Run(i);
        for (Allpass &a : pathQ_) q = a.Run(q);
        ring_[at_] = 0.5f * (i * i + q * q);
        at_ = (at_ + 1) % kRing;
    }
}
