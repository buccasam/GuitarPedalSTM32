// Toggle::Read on the pedal: the GPIO pins. tools/vpedal has its own, for the virtual pedal.
#include "platform/Toggle.h"

#include "main.h"

namespace {

bool Low(GPIO_TypeDef *port, uint16_t pin)
{
    return HAL_GPIO_ReadPin(port, pin) == GPIO_PIN_RESET;
}

}  // namespace

uint8_t Toggle::Read() const
{
    bool up, down;  // Schematic names: up = left, down = right
    if (id_ == ToggleId::Tog1) {
        up = Low(GPIO_INP_SW1_UP_GPIO_Port, GPIO_INP_SW1_UP_Pin);
        down = Low(GPIO_INP_SW1_DOWN_GPIO_Port, GPIO_INP_SW1_DOWN_Pin);
    } else {
        up = Low(GPIO_INP_SW2_UP_GPIO_Port, GPIO_INP_SW2_UP_Pin);
        down = Low(GPIO_INP_SW2_DOWN_GPIO_Port, GPIO_INP_SW2_DOWN_Pin);
    }
    return up ? 0 : (down ? 2 : 1);  // Left 0, middle 1, right 2
}
