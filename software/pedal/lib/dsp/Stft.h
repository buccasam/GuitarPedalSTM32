// Stft: works on a sound's spectrum: cuts it into overlapping frames, hands over each one's frequency bins to change,
// and puts the frames back together.
//
//   Stft<2048, 4> stft_;             // Frame size, and how many frames overlap (4 or more). A third number: how many
//                                    // times a butterfly's work changing a bin is (4), to spread it evenly
//   stft_.Init();
//   stft_.Process(buf, frames, [&](size_t bin, float &re, float &im) { ... });  // bin: 1 .. N / 2 - 1
//
// The transforms are spread over the time between two frames, a little in every block: done at once, a 2048-point one
// would take several times the pedal's time for a block. The price is latency: N samples and the step between frames.
// Changing nothing gives the same sound back, that much later. DC and the topmost bin are dropped.
//
// Measured on the pedal, with what it does to the bins: 40 % of the CPU with <2048, 4> (FbVenus). RAM: 27 N bytes.
#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>

template <size_t N, size_t kOverlap, size_t kBinTicks = 4>
class Stft {
    static_assert((N & (N - 1)) == 0 && N >= 64 && kOverlap >= 4 && N % kOverlap == 0, "N: a power of two");

public:
    static constexpr size_t kHop = N / kOverlap;  // Samples between frames

    void Init()
    {
        for (size_t i = 0; i <= 3 * N / 4; i++) sin_[i] = sinf(6.2831853f * (float) i / (float) N);
        for (size_t i = 0; i < 2 * N; i++) in_[i] = out_[i] = 0.0f;
        for (size_t i = 0; i < N; i++) re_[i] = im_[i] = 0.0f;
        pos_ = start_ = hop_ = done_ = step_ = at_ = 0;
        stage_ = 0;
    }

    template <class Change>
    void Process(float *buf, size_t frames, Change &&change)
    {
        for (size_t i = 0; i < frames; i++) {
            in_[pos_] = buf[i];
            buf[i] = out_[pos_];
            out_[pos_] = 0.0f;
            pos_ = (pos_ + 1) & kMask;
            if (++hop_ == kHop) {
                Work(kTicks - done_, change);  // What's left of the last frame
                start_ = (pos_ - N) & kMask;
                hop_ = done_ = step_ = at_ = 0;
                stage_ = 0;
            }
        }
        const size_t due = kTicks / kHop * hop_ + kTicks % kHop * hop_ / kHop;
        if (due > done_) Work(due - done_, change);
    }

private:
    static constexpr size_t Log2(size_t n) { return n == 1 ? 0 : 1 + Log2(n / 2); }
    static constexpr size_t kMask = 2 * N - 1, kStages = Log2(N), kButterflies = kStages * N / 2;
    // Steps: load, transform, change, reorder, transform back, add to the output
    static constexpr size_t kTicks = 3 * N + kBinTicks * N / 2 + 2 * kButterflies;

    static size_t Reverse(size_t i)
    {
#if defined(__ARM_ARCH_7EM__)
        uint32_t r;
        __asm__("rbit %0, %1" : "=r"(r) : "r"((uint32_t) i));
        return r >> (32 - kStages);
#else
        size_t r = 0;
        for (size_t b = 0; b < kStages; b++) r |= ((i >> b) & 1) << (kStages - 1 - b);
        return r;
#endif
    }
    float Window(size_t i) const { return 0.5f - 0.5f * sin_[(i < N / 2 ? i : N - i) + N / 4]; }  // Hann

    template <class Change>
    void Work(size_t ticks, Change &change)
    {
        done_ += ticks;
        while (ticks > 0) {
            const size_t size = step_ == 1 || step_ == 4 ? N / 2 : step_ == 2 ? kBinTicks * N / 2 : N;
            const size_t end = at_ + ticks < size ? at_ + ticks : size;
            ticks -= end - at_;
            switch (step_) {
            case 0:
                for (size_t i = at_; i < end; i++) {
                    const size_t r = Reverse(i);
                    re_[r] = in_[(start_ + i) & kMask] * Window(i);
                    im_[r] = 0.0f;
                }
                break;
            case 1: case 4: Butterflies(at_, end); break;
            case 2:  // The spectrum back to front (conjugate): transforming that forward is the way back
                for (size_t i = (at_ + kBinTicks - 1) / kBinTicks; i * kBinTicks < end; i++) {
                    if (i == 0) {
                        re_[0] = im_[0] = re_[N / 2] = im_[N / 2] = 0.0f;
                        continue;
                    }
                    float re = re_[i], im = im_[i];
                    change(i, re, im);
                    re_[i] = re_[N - i] = re;
                    im_[i] = -im;
                    im_[N - i] = im;
                }
                break;
            case 3:
                for (size_t i = at_; i < end; i++) {
                    const size_t r = Reverse(i);
                    if (r <= i) continue;
                    const float re = re_[i], im = im_[i];
                    re_[i] = re_[r];
                    im_[i] = im_[r];
                    re_[r] = re;
                    im_[r] = im;
                }
                break;
            default:
                for (size_t i = at_; i < end; i++) {
                    // Overlapping squared Hann windows add up to 3/8 each
                    out_[(start_ + N + kHop + i) & kMask] += re_[i] * Window(i) * (8.0f / 3.0f / (float) (N * kOverlap));
                }
                break;
            }
            at_ = end;
            if (at_ < size) return;
            at_ = 0;
            if ((step_ == 1 || step_ == 4) && ++stage_ < kStages) continue;
            stage_ = 0;
            step_++;
        }
    }

    void Butterflies(size_t from, size_t to)
    {
        const size_t half = (size_t) 1 << stage_, shift = kStages - 1 - stage_;
        for (size_t t = from; t < to; t++) {
            const size_t k = t & (half - 1), a = ((t - k) << 1) + k, b = a + half, w = k << shift;
            const float c = sin_[w + N / 4], s = sin_[w];
            const float re = re_[b] * c + im_[b] * s, im = im_[b] * c - re_[b] * s;
            re_[b] = re_[a] - re;
            im_[b] = im_[a] - im;
            re_[a] += re;
            im_[a] += im;
        }
    }

    float  sin_[3 * N / 4 + 1] = {};
    float  in_[2 * N] = {}, out_[2 * N] = {};  // Rings
    float  re_[N] = {}, im_[N] = {};
    size_t pos_ = 0, start_ = 0, hop_ = 0;  // Where the rings are, where the frame starts, samples since it did
    size_t done_ = 0, step_ = 0, at_ = 0, stage_ = 0;  // How far the work on it is
};
