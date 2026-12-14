// The virtual pedal's hardware: what the pedal's platform/ layer reads and drives, held in memory.
//
// The web app moves the knobs, footswitches and toggles by sending "hw" lines on stdin (Console.cpp), and the
// pedal's own App reads them through the same platform/ functions it uses on the board. The PC-only extras
// (input gain, volume, bypass for before/after) are here too.
#pragma once

#include <atomic>
#include <cstddef>
#include <mutex>

struct Hardware {
    std::atomic<float> controls[7];   // knob1..knob6, exp: 0..1
    std::atomic<bool>  footswitch[2];  // true = held down
    std::atomic<int>   toggle[2];      // 0 left, 1 middle, 2 right
    std::atomic<bool>  led[2];
    std::atomic<bool>  relay{false};   // false = true bypass, as on the board before App_Init turns it on

    // PC only
    std::atomic<float> inputGain{1.0f};  // Linear, applied to the interface's input before the pedal sees it
    std::atomic<float> volume{1.0f};     // Linear, applied to the output
    std::atomic<bool>  bypass{false};    // Hear the input instead of the pedal (before/after)
    std::atomic<bool>  quit{false};      // stdin closed or "quit"
};

extern Hardware hw;

// The engine lock: the audio callback holds it while it runs a buffer, and AudioIO_Lock takes it, as on the board
// (where AudioIO_Lock holds off the audio interrupt). The main loop runs App_Loop without it, as the board's
// does: the board's audio interrupts the loop anywhere, and the PC's audio thread runs alongside it.
// Recursive, so AudioIO_Lock works from inside the audio callback too.
extern std::recursive_mutex engineLock;

// "hw <what> <value>": knob1..6 / exp 0..1, fs1 / fs2 0|1, tog1 / tog2 0|1|2, gain <dB>, volume 0..1,
// bypass 0|1. Returns false if the line isn't one of these.
bool Hardware_Line(const char *line);

// Console: stdin read on its own thread; what the pedal prints is collected and written out by the main loop
void Console_StartReader();
void Console_Flush();
