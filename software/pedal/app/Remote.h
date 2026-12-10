// The UART console: passes each line to the command interpreter (app/Commands.h has the full list), plus
// one command only the pedal has:
//
//   cpu      audio CPU load (average and peak) since the last `cpu`
//
// Lines the pedal sends on its own, without a command, start with '@': "@tempo 120", "@fs1 1".
#pragma once

void Remote_HandleLine(const char *line);
void Remote_PrintStatus();
