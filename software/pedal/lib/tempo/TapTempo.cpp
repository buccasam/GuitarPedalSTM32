#include "lib/tempo/TapTempo.h"

void TapTempo::Init(uint32_t cyclesPerSecond)
{
    cyclesPerSecond_ = cyclesPerSecond;
}

uint32_t TapTempo::CyclesToBpmX100(uint64_t cycles) const
{
    // BPM * 100 = 60 s * 100 * cycles_per_second / interval_cycles, rounded
    return (uint32_t) ((6000ull * cyclesPerSecond_ + cycles / 2) / cycles);
}

void TapTempo::AddInterval(uint32_t cycles)
{
    intervals_[intervalNext_] = cycles;
    intervalNext_ = (intervalNext_ + 1) % kAvgIntervals;
    if (intervalCount_ < kAvgIntervals) {
        intervalCount_++;
    }
}

bool TapTempo::Tap(uint32_t nowMs, uint32_t edgeCycles)
{
    uint32_t intervalMs = nowMs - lastMs_;
    uint32_t intervalCycles = edgeCycles - lastCycles_;
    bool changed = false;

    if (!haveFirst_ || intervalMs > kMaxIntervalMs || intervalCycles == 0) {
        intervalCount_ = 0;  // First tap of a new sequence
        intervalNext_ = 0;
    } else {
        uint32_t tapBpm = CyclesToBpmX100(intervalCycles);
        uint32_t diff = (tapBpm > bpmX100_) ? tapBpm - bpmX100_ : bpmX100_ - tapBpm;
        if (intervalCount_ > 0 && diff > kMatchBpmX100) {
            intervalCount_ = 0;  // Too far from the current tempo: treat as a new tempo
            intervalNext_ = 0;
        }
        AddInterval(intervalCycles);

        uint64_t sum = 0;
        for (uint8_t i = 0; i < intervalCount_; i++) {
            sum += intervals_[i];
        }
        bpmX100_ = CyclesToBpmX100((sum + intervalCount_ / 2) / intervalCount_);
        changed = true;
    }

    haveFirst_ = true;
    lastMs_ = nowMs;
    lastCycles_ = edgeCycles;
    return changed;
}
