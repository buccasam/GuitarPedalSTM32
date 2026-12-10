// One 3-position toggle switch (on-off-on), debounced.
//
// Each switch has an "up" and a "down" pin, pulled low in that position; neither low = middle.
//
// Doesn't: decide what a position means: that's up to the mod matrix routes.
#pragma once

#include <cstdint>

enum class ToggleId : uint8_t {
    Tog1,  // Left (SW1): up PE9, down PA3
    Tog2,  // Right (SW2): up PE13, down PE11
};

class Toggle {
public:
    // Takes the current position as settled.
    void Init(ToggleId id);

    // Call often from the main loop. Returns true when the debounced position changes.
    bool Update(uint32_t nowMs);

    uint8_t Position() const { return stable_; }  // 0 up, 1 middle, 2 down

private:
    uint8_t Read() const;

    ToggleId id_ = ToggleId::Tog1;
    uint8_t  stable_ = 1;
    uint8_t  pending_ = 1;
    uint32_t changedAt_ = 0;
};
