#include "platform/Footswitch.h"

// The debouncing. Reading the pins is in FootswitchPins.cpp, so a PC build (tools/vpedal) can supply its own.

#include "platform/Timing.h"

namespace {

constexpr uint32_t kDebounceMs = 20;

}  // namespace

void Footswitch::Init(FootswitchId id)
{
    id_ = id;
    stable_ = pending_ = ReadPressed();
}

bool Footswitch::Update(uint32_t nowMs)
{
    bool raw = ReadPressed();
    if (raw != pending_) {
        if (pending_ == stable_) {
            edgeCycles_ = Timing_Cycles();  // First edge away from the settled state
        }
        pending_ = raw;
        changedAt_ = nowMs;
    }
    if (pending_ != stable_ && (nowMs - changedAt_) >= kDebounceMs) {
        stable_ = pending_;
        return true;
    }
    return false;
}

// Footswitches pull their pin low when pressed
