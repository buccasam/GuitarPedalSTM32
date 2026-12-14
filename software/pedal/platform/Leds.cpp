#include "platform/Leds.h"

#include "main.h"

void Leds_Set(Led led, bool on)
{
    uint16_t pin = (led == Led::Led1) ? GPIO_PIN_11 : GPIO_PIN_9;
    HAL_GPIO_WritePin(GPIOA, pin, on ? GPIO_PIN_SET : GPIO_PIN_RESET);
}
