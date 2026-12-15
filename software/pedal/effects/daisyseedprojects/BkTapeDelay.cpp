#include "effects/daisyseedprojects/BkTapeDelay.h"

#include <cmath>

namespace {

const char *const kHeadLabels[] = {"1", "2", "3", "1+2", "2+3", "1+3"};
enum { kTime, kRepeats, kHeads, kFlutter, kAge, kBias, kWear, kLowcut };
const ParamDesc kParams[] = {
    {"time", "Time", 50.0f, 1700.0f, 400.0f, "ms", Curve::Log},
    {"repeats", "Repeats", 0.0f, 1.0f, 0.4f, "", Curve::Linear},
    {"heads", "Heads", 0.0f, 5.0f, 1.0f, "", Curve::Stepped, kHeadLabels},
    {"flutter", "Flutter", 0.0f, 1.0f, 0.3f, "", Curve::Linear},
    {"age", "Age", 0.0f, 1.0f, 0.4f, "", Curve::Linear},
    {"bias", "Bias", 0.0f, 1.0f, 0.3f, "", Curve::Linear},
    {"wear", "Wear", 0.0f, 1.0f, 0.2f, "", Curve::Linear},
    {"lowcut", "Low cut", 20.0f, 350.0f, 60.0f, "Hz", Curve::Log},
};

}  // namespace

const ParamDesc *BkTapeDelay::Params(size_t &count) const
{
    count = sizeof(kParams) / sizeof(kParams[0]);
    return kParams;
}

void BkTapeDelay::Init(float sampleRate)
{
    sampleRate_ = sampleRate;
    tape_.Clear();
    delay_ = 0.0f;
    wowAt_ = flutterAt_ = low_ = high_ = dropLeft_ = creaseLeft_ = creaseTo_ = crease_ = 0.0f;
    drop_ = dropTo_ = 1.0f;
    age_ = lowcut_ = -1.0f;
    random_ = 0xA57E1B3Fu;
}

void BkTapeDelay::Update(const float *p, const Context &)
{
    static const float kHeadAt[][2] = {{0.5f, 0.5f}, {1.0f, 1.0f}, {1.5f, 1.5f}, {0.5f, 1.0f}, {1.0f, 1.5f}, {0.5f, 1.5f}};
    const int heads = (int) lroundf(p[kHeads]);
    headA_ = kHeadAt[heads][0];
    headB_ = kHeadAt[heads][1];
    delayTarget_ = 0.001f * p[kTime] * sampleRate_;
    if (delay_ == 0.0f) delay_ = delayTarget_;
    feedback_ = 0.98f * p[kRepeats];
    drive_ = 1.0f + 4.0f * p[kBias];
    wear_ = p[kWear];

    const float f = p[kFlutter], over = fmaxf(0.0f, (f - 0.65f) / 0.35f), broken = over * over;  // The last third: a broken machine
    wowRate_ = (0.15f + 1.85f * f + 2.2f * broken) / sampleRate_;
    flutterRate_ = (2.0f + 12.0f * f + 18.0f * broken) / sampleRate_;
    wowDepth_ = 55.0f * f * f + 40.0f * broken;
    flutterDepth_ = (16.0f * f + 22.0f * broken) * (0.2f + 0.5f * broken);

    if (age_ != p[kAge]) {
        age_ = p[kAge];
        lowpass_ = 1.0f - expf(-6.2831853f * (18000.0f - 16800.0f * age_ * age_) / sampleRate_);
    }
    if (lowcut_ != p[kLowcut]) {
        lowcut_ = p[kLowcut];
        highpass_ = 1.0f - expf(-6.2831853f * lowcut_ / sampleRate_);
    }
}

void BkTapeDelay::Process(float *buf, size_t frames)
{
    constexpr float kSoft = 1.6f;
    for (size_t i = 0; i < frames; i++) {
        // Dropouts and creases come at random, more of both the more worn it is
        if (dropLeft_ <= 0.0f) {
            dropTo_ = 1.0f;
            if (Random() * sampleRate_ < 0.8f * wear_) {
                dropLeft_ = (0.008f + Random() * (0.02f + 0.09f * wear_)) * sampleRate_;
                dropTo_ = 1.0f - wear_ * (0.08f + 0.6f * Random());
            }
        }
        if (creaseLeft_ <= 0.0f) {
            creaseTo_ = 0.0f;
            if (Random() * sampleRate_ < 1.4f * wear_) {
                creaseLeft_ = (0.002f + Random() * (0.006f + 0.024f * wear_)) * sampleRate_;
                creaseTo_ = (2.0f * Random() - 1.0f) * (0.35f + 6.0f * wear_);
            }
        }
        dropLeft_ -= 1.0f;
        creaseLeft_ -= 1.0f;
        drop_ += 0.003f * (dropTo_ - drop_);
        crease_ += 0.02f * (creaseTo_ - crease_);

        wowAt_ += wowRate_;
        flutterAt_ += flutterRate_;
        if (wowAt_ >= 256.0f) wowAt_ -= 256.0f;
        if (flutterAt_ >= 256.0f) flutterAt_ -= 256.0f;
        const float wow = (Noise(wowAt_) + 0.5f * Noise(2.0f * wowAt_)) * (1.0f / 1.5f);

        delay_ += 0.0005f * (delayTarget_ - delay_);
        const float at = delay_ + wowDepth_ * wow + flutterDepth_ * Noise(flutterAt_) + crease_;
        float wet = headA_ == headB_ ? tape_.Read(at * headA_) : 0.5f * (tape_.Read(at * headA_) + tape_.Read(at * headB_));
        low_ += lowpass_ * (wet - low_);
        high_ += highpass_ * (low_ - high_);
        wet = tanhf((low_ - high_) * drop_ * kSoft) / kSoft;

        // Loud repeats feed back less, and the tape squashes them
        const float back = feedback_ / (1.0f + 0.2f * fabsf(wet));
        tape_.Write(tanhf((buf[i] + back * wet) * drive_) / drive_);
        buf[i] = wet;
    }
}

// Smooth noise, -1..1 (Perlin's): 256 long, then round again
float BkTapeDelay::Noise(float at)
{
    const uint32_t cell = (uint32_t) at;
    const float x = at - (float) cell;
    auto slope = [](uint32_t c) { return (((c & 255) * 2654435761u >> 16) & 1) ? 1.0f : -1.0f; };
    const float fade = x * x * x * (x * (6.0f * x - 15.0f) + 10.0f);
    const float a = slope(cell) * x, b = slope(cell + 1) * (x - 1.0f);
    return a + fade * (b - a);
}

// 0..1
float BkTapeDelay::Random()
{
    random_ = 1664525u * random_ + 1013904223u;
    return (float) (random_ >> 8) * (1.0f / 16777216.0f);
}
