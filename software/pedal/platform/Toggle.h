// One 3-position toggle switch (on-off-on), debounced.
//
// The switches move left / middle / right. Each has two pins, named UP and DOWN on the schematic, pulled low
// in their position; neither low = middle. The UP pin is taken as left: if a switch reads the wrong way
// round, swap the two pins in Toggle::Read().
//
// Doesn't: decide what a position means: that's up to the mod matrix routes.
#pragma once

#include <cstdint>

enum class ToggleId : uint8_t {
    Tog1,  // SW1 (the left one): PE9 = left, PA3 = right
    Tog2,  // SW2 (the right one): PE13 = left, PE11 = right
};

class Toggle {
public:
    // Takes the current position as settled.
    void Init(ToggleId id);

    // Call often from the main loop. Returns true when the debounced position changes.
    bool Update(uint32_t nowMs);

    uint8_t Position() const { return stable_; }  // 0 left, 1 middle, 2 right

private:
    uint8_t Read() const;

    ToggleId id_ = ToggleId::Tog1;
    uint8_t  stable_ = 1;
    uint8_t  pending_ = 1;
    uint32_t changedAt_ = 0;
};
