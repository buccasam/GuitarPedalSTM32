// The chain's pitch detector, for effects that follow the notes (effects/synth): made in the chain's own file
// only when it declares pitch settings (CHAIN_PITCH in app/Chain.h), so other chains carry none of its code or
// its ~230 KB of RAM.
//
// Threads: the audio interrupt only copies the input into a ring (Push, a few cycles a sample). The main loop
// (Update) feeds the detector from the ring and, after each frame, publishes the steady notes in one of two
// copies, so the audio side always reads a whole frame. The analysis (a few ms every hop) never runs in the
// interrupt. The ring holds 85 ms: the main loop must come round at least that often.
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <new>

#include "lib/pitch/PitchDetector.h"
#include "lib/pitch/PitchFollow.h"

class ChainPitch {
public:
    virtual bool               Active() const = 0;
    virtual void               Init(float sampleRate, const char *settings) = 0;
    virtual void               Push(const float *in, size_t frames) = 0;  // Audio
    virtual void               Update() = 0;                            // Main loop
    virtual const PitchFollow *Follow() const = 0;                      // Audio: nullptr without a detector
    virtual size_t             Dropped() const = 0;                     // Samples lost: the main loop fell behind
};

template <bool On>
class ChainPitchOf;

template <>
class ChainPitchOf<false> final : public ChainPitch {
public:
    bool               Active() const override { return false; }
    void               Init(float, const char *) override {}
    void               Push(const float *, size_t) override {}
    void               Update() override {}
    const PitchFollow *Follow() const override { return nullptr; }
    size_t             Dropped() const override { return 0; }
};

template <>
class ChainPitchOf<true> final : public ChainPitch {
public:
    bool Active() const override { return true; }

    void Init(float sampleRate, const char *settings) override
    {
        PitchConfig cfg;
        char buf[256];
        strncpy(buf, settings, sizeof(buf) - 1);
        buf[sizeof(buf) - 1] = 0;
        for (char *w = strtok(buf, " "); w; w = strtok(nullptr, " ")) {
            char *eq = strchr(w, '=');
            if (!eq) continue;
            *eq = 0;
            cfg.Set(w, eq + 1);  // Unknown words are skipped: the web app checks them
        }
        det_ = new (ram_) PitchDetector();  // Zeroed RAM, not a copy from flash (see PitchDetector.h)
        det_->Init(sampleRate, cfg);
        int most = cfg.maxNotes < 1 ? 1 : cfg.maxNotes > PitchDetector::kMaxNotes ? PitchDetector::kMaxNotes : cfg.maxNotes;
        follow_.poly = cfg.poly;
        follow_.voices = cfg.poly ? most : 1;
        follow_.held = &frames_[0];
    }

    void Push(const float *in, size_t frames) override
    {
        size_t w = write_.load(std::memory_order_relaxed);
        size_t r = read_.load(std::memory_order_acquire);
        for (size_t i = 0; i < frames; i++) {
            if (w - r >= kRing) {
                dropped_ += frames - i;
                break;
            }
            ring_[w % kRing] = in[i];
            w++;
        }
        write_.store(w, std::memory_order_release);
    }

    void Update() override
    {
        if (!det_) return;
        size_t w = write_.load(std::memory_order_acquire);
        size_t r = read_.load(std::memory_order_relaxed);
        for (; r != w; r++) {
            if (det_->Push(ring_[r % kRing])) {
                int next = 1 - live_;
                frames_[next] = det_->Held();
                live_ = next;
                follow_.held = &frames_[next];  // One aligned pointer write: the audio side sees the old or the new
            }
        }
        read_.store(r, std::memory_order_release);
    }

    const PitchFollow *Follow() const override { return det_ ? &follow_ : nullptr; }
    size_t             Dropped() const override { return dropped_; }

private:
    static constexpr size_t kRing = 4096;  // 85 ms at 48 kHz
    alignas(PitchDetector) static inline unsigned char ram_[sizeof(PitchDetector)];  // Zeroed (.bss)
    static inline float ring_[kRing];

    PitchDetector         *det_ = nullptr;
    std::atomic<size_t>    write_{0}, read_{0};
    size_t                 dropped_ = 0;
    PitchDetector::Frame   frames_[2];
    int                    live_ = 0;
    PitchFollow            follow_;
};
