// Bench: measures what code costs on the processor it runs on, for deciding what fits.
//
//   bench fx                         every module of the chain at its worst: its defaults, then each parameter
//                                    at its min and max, then all at min and all at max (effects on, mix 50 %).
//                                    Also the whole engine at the current settings ("now": the real load),
//                                    and the base every chain has (mod matrix, LFOs, envelopes; not the
//                                    modules' updates, which each fx figure has). The web app's chain editor
//                                    reads these
//   bench pitch [name=value ...]     (firmware built with make BENCH=1; the virtual pedal always has it) the
//                                    pitch detector (lib/pitch) with these settings (PitchConfig::Set names),
//                                    over a second of a synthetic chord (C3 E3 G3, 8 harmonics each)
//
// Shares of the CPU are cycles per second of audio over the clock. The pitch detector's analysis runs once a
// hop, so its cost comes in bursts: its slowest frame shows it has to run outside the audio interrupt, which
// allows 250 us per block. Interrupts are off while each block (or sample) is measured, and the modules run on
// a test chord, so the audio clicks during a run.
#pragma once

// Runs "bench ..." if line is one (true), printing through the console
bool Bench_Command(const char *line);
