// The text commands that control the engine. One interpreter for every place commands come from: the UART
// console (app/Remote), a chain's setup lines, the PC render tool, and later presets and the web app.
//
//   list                                    every parameter:
//                                           param <id> "<name>" <min> <max> <default> "<unit>" lin|log|step [labels]
//   get <id>                                <id> <value>
//   set <id> <value>   or just  <id> <value>    value: a number, or a label ("set flinch.div 1/8")
//   bpm <value>                             set the tempo
//   route <src> <dest> [amount] [mode]      add a route; prints "route <n> ...". amount defaults to 1;
//                                           mode to trigger for tempo.tap, else abs (offset for LFOs).
//                                           Footswitches on a parameter: trigger (flips on each press), abs
//                                           (while held), long (long press), double (double tap)
//   route <src> <dest> <mode> <lo> <hi>     abs, trigger, long or double between two values
//   route <src> <dest> range <lo> <hi>      sweep dest between two values: route lfoA lpf.freq range 300 3000.
//                                           One offset/range route per parameter
//   range <n> <lo> <hi>                     new ends for range route n
//   unroute <n>|all                         remove a route
//   routes                                  list the routes
//   longpress <seconds>                     how long a press is a long press (routes with mode long), 0.3..5
//   doubletap <seconds>                     the most between a double tap's presses (mode double), 0.1..1
//   mode <fs1|fs2> momentary|latch          older presets only: a latching footswitch (route modes do this now)
//   exprange <heel> <toe>                   expression pedal calibration, raw 0..1 readings
//   source <src> <value>                    move a control as if by hand (render tool, web app); knob
//                                           routes take over once it passes the current value. On the
//                                           pedal the hardware overwrites it on the next reading
//   sources                                 current value of every source
//   status                                  tempo, every parameter, the routes
//   dump                                    the whole state as commands that recreate it (a preset):
//                                           chain, bpm, set ..., unroute all, route ..., longpress,
//                                           doubletap, exprange
//   chain <name>                            fails unless this is the chain running (a preset's first line)
//   help
//
// Each command prints its result, then "ok" or "err <reason>". Sources: knob1..6, exp, fs1, fs2, tog1,
// tog2, lfoA..D, env1..4, beat (the tempo's pulse), engaged (the effects are on). Destinations: any parameter id, or tempo.tap.
#pragma once

// Receives the output, one or more whole lines at a time. nullptr = discard.
using CommandOutput = void (*)(const char *text);

// Runs one command line. Returns false if it failed (output then holds "err ...").
bool Commands_Run(const char *line, CommandOutput out);

// The tempo line, also printed when the tempo is tapped: "tempo 120 BPM"
void Commands_PrintTempo(CommandOutput out);
