#include "platform/Footswitch.h"

#include "main.h"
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
bool Footswitch::ReadPressed() const
{
    switch (id_) {
    case FootswitchId::Fs1:
        return HAL_GPIO_ReadPin(GPIO_In_Footsw_GPIO_Port, GPIO_In_Footsw_Pin) == GPIO_PIN_RESET;
    case FootswitchId::Fs2:
        return HAL_GPIO_ReadPin(GPIO_input_Footswitch2_or_ledR_GPIO_Port, GPIO_input_Footswitch2_or_ledR_Pin) == GPIO_PIN_RESET;
    }
    return false;
}
