// Text commands over the UART console, one line at a time:
//
//   list                  every parameter: param <id> "<name>" <min> <max> <default> "<unit>" lin|log|step [labels]
//   get <id>              <id> <value>
//   set <id> <value>      value is a number, or a label for choices ("set flinch.div 1/8")
//   bpm <value>           set the tempo
//   status                tempo and every parameter's value
//   cpu                   audio CPU load (average and peak) since the last `cpu`
//   duty <n>, or just <n> shortcut for "set flinch.duty <n>"
//   help
//
// Every command ends with "ok" or "err <reason>". See ARCHITECTURE.md for the full protocol to come.
#pragma once

void Remote_HandleLine(const char *line);
void Remote_PrintStatus();
void Remote_PrintTempo();
