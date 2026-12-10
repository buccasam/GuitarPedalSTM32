// The pedal application: connects the hardware (platform/) to the effect.
//
// Every millisecond it reads the knobs, expression, footswitches and toggles into the mod matrix, which
// applies the routes (lib/mod/ModMatrix.h); the LEDs show led.1 / led.2. The UART console takes commands
// (app/Remote.h).
//
// Core/Src/main.cpp calls these once CubeMX has set up the clocks and peripherals.
#pragma once

void App_Init();
void App_Loop();  // One pass of the main loop; main() calls it forever

// Audio CPU load in percent of the time available per block: average since the last call, and the
// highest single block since the last call. Each call starts a new measurement.
void App_CpuLoad(float *average, float *peak);
