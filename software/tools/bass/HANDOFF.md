# Bass synth work: handoff

Status: **paused** (December 2026), waiting on hardware to test with. Everything builds and is scored offline,
but nothing has run on the pedal or been listened to on hardware. Read this first, then [README.md](README.md)
for the full result tables and the commands to reproduce them.

## Goal (from the owner)

A bass effect that sounds as close as possible to a **saw wave that follows the playing, with no perceived
delay**. Variants are welcome (square, octaves, sub). Polyphony would be a bonus. CPU had no limit while
prototyping.

The core idea: a pitch can't be known until about one period has passed (24 ms at low E) plus settling time. So
for the first 0–100 ms, play something that needs no pitch, then fade in the tracked oscillator. The owner
suggested starting with a square, which is easy to make with no delay, and morphing it into a saw once the
pitch is known.

## What exists

| Path | What |
|---|---|
| `software/pedal/lib/pitch/BassTracker.h` | New header-only bass pitch tracker: a sliding McLeod NSDF with pluck detection. Its design is explained in the comment at the top. |
| `software/pedal/effects/basssynth/BassSynth.{h,cpp}` | **The main effect**: a mono saw or square with zero-latency start sounds. Recommended setting: start = ramp. |
| `software/pedal/effects/basssynth/BassPolySaw.{h,cpp}` | Polyphonic prototype: a complex filter bank with a saw per active band and a harmonic sieve. |
| `software/pedal/app/chains/bass_synth.cpp` | Chain: knob1 tone, knob2 sub, knob3 dry, knob4 morph, knob5 glide, knob6 level. |
| `software/pedal/app/chains/bass_poly.cpp` | Chain: knob1 floor, knob2 tone, knob3 dry, knob6 level. |
| `software/tools/bass/` | Offline test kit: dataset loader, trackers and sound scoring, renders, demos. See the README. |

Nothing in the repo outside these paths was changed. The DEVELOPMENT.md chain table does not list the two new
chains yet.

## Not in git: rebuild these

`samples/` is git-ignored, and so is `software/tools/bass/out/`.

- **Dataset:** IDMT-SMT-BASS-SINGLE-TRACKS (Fraunhofer IDMT, freely downloadable). Put it at
  `samples/IDMT-SMT-BASS-SINGLE-TRACKS/` with its `audio/` and `annotation/` folders. `bassdata.py` reads it from
  there.
- **Refined onsets:** the dataset's annotated onsets are often 10–45 ms early. `bassdata.refined()` moves them to
  the audible attack and caches the result in `out/onsets.json`, which is rebuilt automatically.
- **Renders and scores:** `render_all.py` (it uses `software/tools/render` with `make`), then `eval_poly.py`.
- **Listening demos:** `make_demos.py` writes 20 excerpts to `samples/renders/bass_synth/`.
- **Tools needed:** Python with numpy and scipy, g++ on PATH, and on Windows Git's sh. Run the Python scripts
  from files, not stdin, because ProcessPool fails from stdin on Windows.

## Key results (details in README)

- **Tracker:** BassTracker has a median delay of 28 ms, gets the right note within 50 ms 92% of the time, and
  plays a wrong first note 12% of the time. The existing PitchDetector fast preset scores 30 ms / 82% / 50%.
- **Sound score** (perfect saw 0.93, dry 0.70, perfect saw 40 ms late 0.45):
  - BassSynth ramp: **0.84** at 1 ms delay.
  - BassSynth square: 0.83. Fuzz: 0.82. Dry: 0.81. Octave down: 0.83.
  - BassSynth with no start sound: 0.48 at 28 ms delay.
  - Best existing effects: BkPolyOctave down 0.73, Rectifier down 0.71.
- **Double stops** (share explained at 80–150 ms): BassPolySaw 0.84 against mono BassSynth 0.53.
- **Flash:** bass_synth is 87.5 KB and bass_poly 80.9 KB of the 128 KB.
- **CPU:** only estimated from PC timings (`out/microbench.cpp`). BassSynth is about 102 ns/sample on the PC,
  roughly 20–45% of the H7B0. BassPolySaw is about 160 ns/sample, roughly 30–70%. **Not measured on the chip.**

## How BassSynth works, per sample

1. `BassTracker::Push()`. On a pluck, stop the oscillator, reset the ramp, and damp the comparator envelope.
2. When the tracker holds a note: start the saw (PolyBLEP, falling) **phase-aligned with the comparator**, using
   the time since its last rise. If glide is on, slide to the note instead.
3. Envelope: a peak follower that holds each peak for 1.25 periods.
4. Comparator: two biquad low-passes with the cutoff at 1.5× the note (250 Hz with no note), then a Schmitt
   trigger with hysteresis of 0.35× the envelope. Flip-flops give −1 and −2 octaves; a full-wave signal gives +1.
5. Ramp start: a saw reset on every comparator rise, running at the last measured period. A new period is
   accepted only if it is within 20% of the last or the pending one.
6. Morph from the start sound to the oscillator over `morph` ms (default 10), and back over 2 ms.

## Things tried that did not work (don't repeat)

- **YIN or block detectors for bass:** too slow (YIN's median is 61 ms).
- **changeMs = 20 in the tracker:** wrong first notes stuck. Keep it at 2 and use `keep = 0.75` instead.
- **Setting the comparator cutoff from `Raw()`, or waiting for a comparator edge before starting the
  oscillator:** both made the synth worse. The fix is to set the phase from the time since the last rise.
- **A 4–16 ms pluck comparison window:** false plucks from the high-frequency spike in every period of low
  notes. 4–36 ms fixed it.
- **Scoring pitch on slides, bends, dead notes or harmonics:** they're excluded on purpose.
- **Scoring metric pitfalls:** median-gain saw distance (a sine beat a square), and the octave-up check in
  windows under 1.5 periods.

## Next steps (in order)

1. **On hardware:** flash `make CHAIN=bass_synth` and play it. Tune `morph` (knob4) and the start sound by ear;
   the metric can't judge feel. Try every start sound: ramp, square, fuzz, dry.
2. **Measure CPU** with the pedal's "bench fx". If it's too high: float sums in BassTracker instead of double, a
   ring buffer for the fixed-window energy, a lower analysis rate, fewer or decimated poly bands.
3. **Slides and bends:** the held filter only follows them in steps. Try a glide mode that follows `Raw()`
   between plucks.
4. **Poly:** thirds are weakest. Improve the harmonic sieve, and decimate the bands to cut CPU.
5. Add `bass_synth` and `bass_poly` to the chain table in DEVELOPMENT.md once they've been tried on hardware.
