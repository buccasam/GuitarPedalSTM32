// The two LEDs, on or off. Names match the board's LED1 / LED2.
//
// In the one-footswitch build these pins drive the RGB LED (D3) instead: PA11 blue, PA9 green.
// Its red leg shares PA8 with FS2, so only one of the two builds can be fitted.
//
// They're plain GPIO for now. With TIM PWM they could take a brightness, for LED destinations in the mod
// matrix (see ARCHITECTURE.md).
#pragma once

enum class Led {
    Led1,  // PA11, net LED_B (via R15)
    Led2,  // PA9,  net LED_G (via R26)
};

void Leds_Set(Led led, bool on);
