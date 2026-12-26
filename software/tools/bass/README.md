# Bass synth: tracking and "zero-delay" saw

Picking this up later? Start with [HANDOFF.md](HANDOFF.md).

These tools measure how well the pedal's effects turn a bass into a synth, using the annotated
IDMT-SMT-BASS-SINGLE-TRACKS recordings in `samples/`. They were used to build two new effects:

| Effect | Chain | What it does |
|---|---|---|
| **BassSynth** (`pedal/effects/basssynth/BassSynth`) | `bass_synth` | A mono saw or square that follows the bass. It has a zero-latency "start" sound that covers the time the tracker needs. |
| **BassPolySaw** (`pedal/effects/basssynth/BassPolySaw`) | `bass_poly` | A polyphonic prototype: a filter bank with one saw per active note. |

Both chains build for the H7B0. bass_synth uses 87.5 KB of the 128 KB flash and bass_poly uses 80.9 KB.

## The problem and the trick

You cannot know a bass note's pitch until about one period has passed (24 ms for low E) and the detector has
settled. A saw that waits for the pitch arrives about 30 ms late, which the player feels.

BassSynth covers that gap with a sound that needs no pitch:

- **ramp** (default, the "square that morphs into a saw" idea): a comparator (low-pass, then a Schmitt trigger)
  follows the string's own zero crossings with no delay. Each rising edge resets a saw that runs at the last
  measured period. So it is saw-shaped and in tune from the first cycle on repeated notes, and square-ish on new
  ones.
- **square**: the comparator square itself, with flip-flop dividers for octaves down.
- **fuzz** / **dry**: the bass shaped, or the bass itself.
- **none**: silence until the pitch is known, for comparison.

Once the tracker has the note, the real oscillator starts phase-aligned with the comparator and morphs in over
`morph` ms (default 10).

## The tracker: `pedal/lib/pitch/BassTracker.h`

BassTracker is a sliding McLeod NSDF, updated on every analysis sample at about 6 kHz. It is built for bass:

- **Running sums for every lag over a fixed 8 ms window**, so a new reading arrives every sample, not every
  block.
- **Pluck detection**: when high-frequency energy jumps 6 dB over the loudest of the previous 4–36 ms, the
  tracker forgets the old note. After that it only trusts lags whose window lies entirely after the pluck, so
  the old note cannot leak into the new one.
- **Shortest strong peak** (≥ 0.9 × best and ≥ 0.8 clarity), refined with a parabola. A half-period check
  catches octave errors.
- **A small held filter**: a new note needs 2 ms of agreement, and a "keep" margin stops flicker between
  neighbouring readings.

Scores on the 17 tracks, with onsets refined to the audible attack (`eval_pitch.py`, `eval_track.py`):

| Tracker | Median latency | Right within 50 ms | Wrong note first |
|---|---|---|---|
| Existing PitchDetector, fast preset | 30 ms | 82% | 50% |
| Existing PitchDetector, YIN | 61 ms | 20% | 4% |
| BassTracker without pluck detection | 25 ms | 93% | 36% |
| **BassTracker** | **28 ms** | **92%** | **12%** |

## Sound scores (`eval_sound.py`)

The score combines three things per note in time windows after the onset, with early windows weighted most:

- **Present**: the output has level.
- **Pitch**: the energy is at the note's harmonics.
- **Saw**: the harmonic shape is close to a 1/h saw.

As reference points, an ideal saw scores 0.93, the dry bass 0.70, and an ideal saw arriving 40 ms late 0.45.

| Effect (`render_all.py` name) | Score | Median delay |
|---|---|---|
| BassSynth, saw, start ramp (`bs-saw-ramp`) | **0.84** | 1 ms |
| BassSynth, saw, start square | 0.83 | 1 ms |
| BassSynth, saw, octave down, ramp / square | 0.83 / 0.82 | 1 ms |
| BassSynth, saw, start fuzz | 0.82 | 1 ms |
| BassSynth, saw, start dry | 0.81 | 0 ms |
| BassPolySaw (on single notes) | 0.73 | 0 ms |
| Existing BkPolyOctave, down | 0.73 | |
| Existing Rectifier, down | 0.71 | |
| Existing MiPitchShifter, down | 0.69 | |
| BassSynth square wave / saw + sub (scored against a saw, so low by design) | 0.68 | 1 ms |
| Existing Synth, fast preset (with envelope) | 0.62 (0.64) | about 30 ms |
| BassSynth, saw, no start sound | 0.48 | 28 ms |

Split by playing style and register with `breakdown.py`.

**Double stops** (`eval_poly.py`, 160 pairs of real notes mixed together). "Both" is the share of the output
energy that the two notes' harmonic series explain together, at 30–80, 80–150 and 150–300 ms after the onset:

| | 30–80 ms | 80–150 ms | 150–300 ms |
|---|---|---|---|
| The dry pairs themselves | 0.94 | 0.98 | 0.94 |
| BassPolySaw (start dry) | 0.74 | 0.84 | 0.83 |
| BassPolySaw, no start | 0.58 | 0.66 | 0.81 |
| BassSynth (mono) | 0.65 | 0.53 | 0.37 |

Thirds are the hardest interval. The poly effect is a working prototype, not finished.

## CPU

Measured on a PC (`out/microbench.cpp`) and compared with existing effects measured on both PC and pedal:

| Effect | PC ns/sample | Pedal estimate |
|---|---|---|
| Rectifier | 12 | 15 M cycles/s (measured) |
| BassSynth | 102 | about 20–45% of the H7B0 |
| BassPolySaw | 160 | about 30–70% of the H7B0 |
| BkPolyOctave | 357 | 187 M cycles/s (measured) |

Run `bench fx` on the pedal for real numbers. If needed, there is room to cut the cost:

- Float sums in the tracker.
- A ring buffer for the fixed-window energy.
- A lower analysis rate.
- Decimated poly bands.

## Reproduce

Run from the repo root. Python needs numpy and scipy, g++ must be on PATH, and on Windows the scripts must be
run from files, not stdin.

```sh
python software/tools/bass/make_refs.py            # reference outputs
python software/tools/bass/eval_pitch.py           # existing block detector
python software/tools/bass/eval_track.py           # BassTracker (builds out/track.exe)
python software/tools/bass/render_all.py           # every effect: render + score (or names, --score-only)
python software/tools/bass/eval_poly.py poly-saw bs-saw-ramp --by-interval
python software/tools/bass/make_demos.py           # listening files -> samples/renders/bass_synth/
```

Diagnostics: `diag_track.py` (errors by time and interval), `diag_onsets.py` (pluck detector),
`breakdown.py` (scores by style and register).

## Next steps

- Listen on the pedal. Tune `morph` and the start sound by ear, since the metric cannot judge feel.
- Measure CPU on the chip, then apply the optimisations above if needed.
- Tracking: slides and bends are not scored and are only followed by the held filter. A glide mode that
  follows `Raw()` could help.
- Poly: a better harmonic sieve for thirds, and fewer, decimated bands.
