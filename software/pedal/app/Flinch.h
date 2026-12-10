// Flinch: momentary semiquaver stutter.
//
// While held, the last semiquaver played before the press is frozen and retriggered every semiquaver.
// When not held, the input passes straight through. See Flinch.cpp for how the slice is captured and how
// the duty cycle shapes each repeat.
//
// The setters are called from the main loop; Flinch_Process runs in the audio interrupt.
// No hardware access. Becomes an Effect in effects/flinch/ in roadmap step 3.
#pragma once

#include <cstdint>

constexpr uint32_t kFlinchDutyMin     = 10;   // 10% of each semiquaver plays, then 90% silence
constexpr uint32_t kFlinchDutyMax     = 200;  // Each repeat runs on for a second semiquaver, overlapping the next
constexpr uint32_t kFlinchDutyDefault = 100;  // Repeats back to back

// One semiquaver in samples at the given tempo (BPM * 100), capped at the 30 BPM maximum.
uint32_t Flinch_SemiquaverSamples(uint32_t bpmX100);

void     Flinch_SetHeld(bool held);           // Footswitch down = stutter
void     Flinch_SetSliceLen(uint32_t samples);  // Takes effect on the next press
void     Flinch_SetDuty(uint32_t duty);       // kFlinchDutyMin..kFlinchDutyMax, applies straight away

uint32_t Flinch_SliceLen();
uint32_t Flinch_Duty();
float    Flinch_Gain();  // Volume compensation for the current duty

// One sample in, one out. Audio interrupt only.
float Flinch_Process(float in);
