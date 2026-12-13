// Bench (firmware built with make BENCH=1; the virtual pedal always has it): measures what the pitch detector (lib/pitch) costs on the processor it runs on, for deciding what fits.
//
//   bench pitch [name=value ...]     the detector, with these settings (PitchConfig::Set names), over a second
//                                    of a synthetic chord (C3 E3 G3, 8 harmonics each, at 48 kHz)
//
// Prints its average share of the CPU (cycles per second of audio over the clock) and its slowest frame (the
// analysis runs once a hop, so the cost comes in bursts: on the pedal it has to run outside the audio
// interrupt, which allows 250 us per block). Interrupts are off while each sample is measured, so the audio
// may click during the run.
#pragma once

// Runs "bench ..." if line is one (true), printing through the console
bool Bench_Command(const char *line);
