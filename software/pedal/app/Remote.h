// The UART console: passes each line to the command interpreter (app/Commands.h has the full list), plus
// one command only the pedal has:
//
//   cpu        audio CPU load (average and peak) since the last `cpu`
//   watch on   every 50 ms: "@src <knob1..6> <exp> <fs1> <fs2> <tog1> <tog2> <lfoA..D>", "@led <1> <2>",
//              "@eff <id> <value>" for each parameter an LFO or range sweeps (where it is now), and
//              "@set <id> <value>" for each parameter changed since (by a knob, a switch, a command)
//   watch off
//
// Lines the pedal sends on its own, without a command, start with '@': "@tempo 120", "@fs1 1".
#pragma once

#include <cstdint>

void Remote_HandleLine(const char *line);
void Remote_PrintStatus();
void Remote_Poll(uint32_t nowMs);  // Main loop: sends the watch lines when they're due
