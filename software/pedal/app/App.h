// The pedal application: connects the hardware (platform/) to the effect.
//
// Today it runs Flinch: hold FS1 to stutter, tap FS2 for the tempo, and set the duty cycle over the
// UART console ("duty 50", "status").
//
// Core/Src/main.cpp calls these once CubeMX has set up the clocks and peripherals.
#pragma once

void App_Init();
void App_Loop();  // One pass of the main loop; main() calls it forever

// Audio CPU load in percent of the time available per block: average since the last call, and the
// highest single block since the last call. Each call starts a new measurement.
void App_CpuLoad(float *average, float *peak);
