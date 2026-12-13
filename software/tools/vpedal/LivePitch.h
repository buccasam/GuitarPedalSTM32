// Live pitch detection on the virtual pedal's input, for the web app's Pitch tab (PC only for now: on the
// board nothing runs the detector yet).
//
// The audio callback copies the input (after --gain) into a ring; a thread of its own runs the pitch detector
// (pedal/lib/pitch) on it, so a slow analysis never holds up the audio, and prints a line per frame:
//   @pitchinfo <analysis rate> <window s> <hop s> <delay s> <multiply-adds/s>     once, when it starts
//   @pitch <seconds> <level dB> <held main> <n> <midi> <strength>... <n> <midi> <strength>...
// the second being the frame's raw notes, then the held ones (the same frames as the render tool's --pitch-out).
//
// Lines from the web app on stdin, with no reply (like "hw" lines):
//   pitch on <name=value ...>    start, or restart with these settings (PitchConfig::Set names)
//   pitch off
#pragma once

#include <cstddef>

bool LivePitch_Line(const char *line);           // False if the line isn't a pitch line
void LivePitch_Feed(const float *in, size_t n);  // From the audio callback: the input the pedal sees
void LivePitch_Stop();                           // At exit
