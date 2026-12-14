#include "platform/Toggle.h"

// The debouncing. Reading the pins is in TogglePins.cpp, so a PC build (tools/vpedal) can supply its own.

namespace {

constexpr uint32_t kDebounceMs = 20;

}  // namespace

void Toggle::Init(ToggleId id)
{
    id_ = id;
    stable_ = pending_ = Read();
}

bool Toggle::Update(uint32_t nowMs)
{
    uint8_t raw = Read();
    if (raw != pending_) {
        pending_ = raw;
        changedAt_ = nowMs;
    }
    if (pending_ != stable_ && (nowMs - changedAt_) >= kDebounceMs) {
        stable_ = pending_;
        return true;
    }
    return false;
}
