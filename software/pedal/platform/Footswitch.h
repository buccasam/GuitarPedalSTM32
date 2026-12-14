// One debounced footswitch.
//
// A change counts once the pin has stayed at its new level for 20 ms. The cycle count of the very first
// edge (before contact bounce) is kept, so tap tempo can time presses to the microsecond.
//
// Doesn't: know what a footswitch does (momentary, latching, tap): that's up to the app.
#pragma once

#include <cstdint>

enum class FootswitchId : uint8_t {
    Fs1,  // PC11
    Fs2,  // PA8, shared with the RGB LED's red leg (net LED_R) in the one-footswitch build
};

class Footswitch {
public:
    // Takes the current state as settled, so a switch held at power-up doesn't report a press.
    void Init(FootswitchId id);

    // Call often from the main loop. Returns true when the debounced state changes.
    bool Update(uint32_t nowMs);

    bool     Down() const { return stable_; }
    uint32_t EdgeCycles() const { return edgeCycles_; }  // Timing_Cycles() at the first edge of the last change

private:
    bool ReadPressed() const;

    FootswitchId id_ = FootswitchId::Fs1;
    bool     stable_     = false;  // Debounced state
    bool     pending_    = false;  // Last raw state seen
    uint32_t changedAt_  = 0;      // Tick when pending_ last changed
    uint32_t edgeCycles_ = 0;
};
