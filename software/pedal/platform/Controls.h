// The 6 knobs and the expression input: ADC1 scans them with DMA, triggered by TIM3.
//
// Gives raw readings only. Scaling, smoothing and assigning knobs to parameters belong to lib/params and
// lib/mod (roadmap steps 3 and 4).
#pragma once

#include <cstddef>
#include <cstdint>

constexpr size_t kControlCount = 7;  // 6 knobs + expression, in ADC1 rank order (see MX_ADC1_Init)

// Calibrates ADC1 and starts the continuous scan.
void Controls_Start();

// Latest reading of control i, 0..65535.
uint16_t Controls_Raw(size_t i);
