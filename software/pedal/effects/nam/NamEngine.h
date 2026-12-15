// TONE3000's engines for Neural Amp Modeler A2 captures (deps/nam), whichever of them this is built for: C, so it can be
// included by both the engines' own .c files (which take only the sizes from here) and the effects.
#pragma once

// The most samples they take at a time. The pedal's blocks are 12; the smaller this is, the less memory they need
#define NAM_A2LITE_MAX_BUFFER_SIZE 16
#define NAM_A2FULL_MAX_BUFFER_SIZE 16
#define NAM_MAX_FRAMES 16

#ifdef __cplusplus
extern "C" {
#if defined(__ARM_ARCH_7EM__)
#include "nam/engines/cortex-m7/a2lite-b16/nam_a2lite.h"
#include "nam/engines/cortex-m7/a2full/nam_a2full.h"
#else
#include "nam/engines/simd/a2lite/nam_a2lite.h"
#include "nam/engines/simd/a2full/nam_a2full.h"
#endif
}
#endif
