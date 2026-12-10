// Footswitch::ReadPressed on the pedal: the GPIO pins. tools/vpedal has its own, for the virtual pedal.
#include "platform/Footswitch.h"

#include "main.h"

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
