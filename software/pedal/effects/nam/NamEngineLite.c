// Compiles the A2-Lite engine: the assembly one for the pedal's Cortex-M7, the SIMD one for a PC. See NamEngine.h
#if defined(__ARM_ARCH_7EM__)
#pragma GCC optimize("fast-math")  // As its README asks; the Makefile builds for -O3
#endif
#include "effects/nam/NamEngine.h"

#if defined(__ARM_ARCH_7EM__)
#include "nam/engines/cortex-m7/a2lite-b16/nam_a2lite.c"
#else
#include "nam/engines/simd/a2lite/nam_a2lite.c"
#endif
