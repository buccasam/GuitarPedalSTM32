// Live pitch detection on the virtual pedal's input, for the web app's Pitch tab (PC only for now: on the
// board nothing runs the detector yet), and recording that input to a WAV.
//
// The audio callback copies the input (after --gain) into a ring; a thread of its own runs the pitch detector
// (pedal/lib/pitch) on it, so a slow analysis never holds up the audio, and prints a line per frame:
//   @pitchinfo <analysis rate> <window s> <hop s> <delay s> <multiply-adds/s>     once, when it starts
//   @pitch <seconds> <level dB> <held main> <n> <midi> <strength>... <n> <midi> <strength>...
// the second being the frame's raw notes, then the held ones (the same frames as the render tool's --pitch-out).
//
// Recording writes the input as it comes, 48 kHz 24-bit mono, to <dir>/<name>.wav (dir: --rec-dir), and
// what the detector showed meanwhile, if it's on, to <name>.pitch.txt: a "#" line with its settings, then
// its @pitchinfo and @pitch lines, timed from the start of the recording. A name already used gets -2, -3...
// added, so nothing is overwritten. It prints
//   @pitchrec started <name>.wav          @pitchrec saved <name>.wav <seconds>          @pitchrec error <why>
//
// Lines from the web app on stdin, with no reply (like "hw" lines):
//   pitch on <name=value ...>    start, or restart with these settings (PitchConfig::Set names)
//   pitch off
//   pitch rec <name>             start recording (name: letters, digits, - _ .)
//   pitch rec off                stop and save
#pragma once

#include <cstddef>

void LivePitch_SetRecordDir(const char *dir);    // Where recordings go; none, no recording
bool LivePitch_Line(const char *line);           // False if the line isn't a pitch line
void LivePitch_Feed(const float *in, size_t n);  // From the audio callback: the input the pedal sees
void LivePitch_Stop();                           // At exit: saves a recording still going
