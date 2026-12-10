// The two LEDs, on or off.
//
// They're plain GPIO for now. With TIM PWM they could take a brightness, for LED destinations in the mod
// matrix (see ARCHITECTURE.md).
#pragma once

enum class Led {
    Led1,  // PA9
    Led2,  // PA11, the right-hand LED
};

void Leds_Set(Led led, bool on);
