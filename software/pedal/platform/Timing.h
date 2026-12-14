// Time: the 1 ms system tick, and the CPU cycle counter (DWT) for precise intervals.
//
// The cycle counter runs at the CPU clock (280 MHz), so it wraps every ~15 s. Use it for short intervals,
// and milliseconds for anything longer.
#pragma once

#include <cstdint>

void     Timing_Init();    // Starts the cycle counter
uint32_t Timing_Millis();  // Milliseconds since start-up
uint32_t Timing_Cycles();  // CPU cycles, wraps every ~15 s
uint32_t Timing_CpuHz();   // Cycles per second
