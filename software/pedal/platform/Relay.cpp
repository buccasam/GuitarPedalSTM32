#include "platform/Relay.h"

#include "main.h"

namespace {

constexpr uint32_t kMuteMs = 40;  // Output muted this long around a relay switch

bool     muted   = false;
uint32_t mutedAt = 0;

}  // namespace

void Relay_Init()
{
    HAL_GPIO_WritePin(GPIO_Out_Bypass_GPIO_Port, GPIO_Out_Bypass_Pin, GPIO_PIN_RESET);
}

void Relay_Set(bool on, uint32_t nowMs)
{
    HAL_GPIO_WritePin(GPIO_Out_Mute_GPIO_Port, GPIO_Out_Mute_Pin, GPIO_PIN_SET);
    muted = true;
    mutedAt = nowMs;

    HAL_GPIO_WritePin(GPIO_Out_Bypass_GPIO_Port, GPIO_Out_Bypass_Pin, on ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

void Relay_Update(uint32_t nowMs)
{
    if (muted && (nowMs - mutedAt) >= kMuteMs) {
        HAL_GPIO_WritePin(GPIO_Out_Mute_GPIO_Port, GPIO_Out_Mute_Pin, GPIO_PIN_RESET);
        muted = false;
    }
}
