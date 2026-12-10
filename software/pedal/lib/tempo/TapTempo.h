// Tap tempo: turns presses into a tempo.
//
// - A gap longer than 2 s makes a tap the first of a new sequence.
// - An interval within +-10 BPM of the current tempo joins a moving average of the last 4 intervals (5 taps).
// - An interval further off starts a new tempo from that one interval.
//
// Each tap comes with two times: CPU cycles for precision, and milliseconds for the 2 s timeout
// (the cycle counter wraps every ~15 s).
//
// It only measures taps: the tempo the pedal plays at lives in TempoClock, which the app sets from Bpm().
// No hardware access.
#pragma once

#include <cstdint>

class TapTempo {
public:
    void Init(uint32_t cyclesPerSecond);

    // Returns true when the tap produced a tempo (the second tap of a sequence onwards).
    bool Tap(uint32_t nowMs, uint32_t edgeCycles);

    // BPM * 100 (12000 = 120.00 BPM), or 0 until two taps have been made.
    uint32_t BpmX100() const { return bpmX100_; }
    float    Bpm() const { return (float) bpmX100_ / 100.0f; }

private:
    static constexpr uint32_t kMaxIntervalMs = 2000;  // 30 BPM; a longer gap starts a new sequence
    static constexpr uint8_t  kAvgIntervals  = 4;
    static constexpr uint32_t kMatchBpmX100  = 1000;  // +-10.00 BPM

    uint32_t CyclesToBpmX100(uint64_t cycles) const;
    void     AddInterval(uint32_t cycles);

    uint32_t cyclesPerSecond_ = 0;
    uint32_t lastMs_ = 0;
    uint32_t lastCycles_ = 0;
    bool     haveFirst_ = false;  // A first tap is waiting for its second
    uint32_t bpmX100_ = 0;
    uint32_t intervals_[kAvgIntervals] = {};  // Recent intervals in CPU cycles (ring buffer)
    uint8_t  intervalCount_ = 0;              // How many entries are valid
    uint8_t  intervalNext_ = 0;               // Ring buffer write position
};
