# Firmware Architecture

How the pedal firmware is organised, and the rules that keep it modular. This is the plan to work towards. The
[Roadmap](#roadmap) says what exists today.

See [DEVELOPMENT.md](DEVELOPMENT.md) for building and flashing.

## Goals

- **Write each thing once.** Tap tempo, LFOs, debouncing and the codec are shared by every effect, never copied into one.
- **Small pieces you can read.** One module per file, each under ~300 lines, with a header comment saying what it does and what it doesn't.
- **Effects are pure DSP.** They can be tested on a PC with WAV files, without flashing the board.
- **Controls are data, not code.** Which knob drives which parameter, the LFOs and their tempo multiples are a routing table you edit live from a web page over UART.
- **Structure stays simple.** The effect chain is a short C++ file. Changing it means a reflash, and that's fine.

## Layers

```
            ┌───────────────────────────────────────────────┐
            │ tools/web (browser)    tools/render (PC)      │   off the pedal
            └───────────────┬───────────────────────────────┘
                            │ text protocol over UART (ST-Link VCP)
┌───────────────────────────┴───────────────────────────────────┐
│ app/      main loop, Remote (protocol), chain, presets         │
├────────────────────────────────────────────────────────────────┤
│ effects/  Flinch, Delay, ...        pure DSP, no HAL           │
├────────────────────────────────────────────────────────────────┤
│ lib/      params, mod matrix, tempo, LFOs, buffers, envelopes  │
│           + deps/DaisySP              no HAL                   │
├────────────────────────────────────────────────────────────────┤
│ platform/ audio I/O, codec, ADC, footswitches, LEDs, relay,    │
│           UART console, flash storage, CPU meter    HAL only   │
├────────────────────────────────────────────────────────────────┤
│ Core/     CubeMX-generated init (clocks, DMA, pins)            │
└────────────────────────────────────────────────────────────────┘
```

Rules:

1. **Only `platform/` and `Core/` include STM32 HAL headers.** `lib/`, `effects/` and `app/chain*` must compile on a PC.
2. **Dependencies point down only.** An effect never knows about knobs, footswitches or UART; it only sees parameter values.
3. **`Core/` stays as CubeMX generates it.** `main()` initialises the hardware and then calls `App_Init()` / `App_Loop()`.
   Our code lives outside `Core/`, so regenerating from the `.ioc` file never overwrites it.
4. **Nothing allocates after `Init()`.** All buffers are static and sized at compile time.
5. **The audio interrupt never prints, blocks or touches flash.** UART, protocol parsing and preset saving run in the main loop.

### Directory layout

```
software/
  deps/DaisySP/                 submodule: oscillators, filters, delay lines, ...
  stm32h7b0vbt6_guitar_pedal/   CubeMX project + Makefile (Core/, Drivers/, linker scripts)
  pedal/
    platform/   AudioIO, Codec (CS4270), Controls (6 knobs + EXP), Footswitch, Toggle, Leds,
                Relay, Console (UART3), Timing (ms tick + cycle counter), Storage (flash), CpuMeter
    lib/
      params/   ParamDesc, ParamRegistry, smoothing, curves
      mod/      ModMatrix, sources (knob, exp, footswitch, toggle, SyncedLfo)
      tempo/    TapTempo, TempoClock
      dsp/      HistoryBuffer, SCurve/fades, ...  (software/util/ moves in here over time)
    effects/
      flinch/   Flinch.h, Flinch.cpp
      selftest/ the fx/test board checks, as an effect
    app/
      App.cpp     App_Init / App_Loop / audio callback glue
      Remote.cpp  text protocol
      Presets.cpp
      chains/     one file per build: flinch.cpp, selftest.cpp, ...
  tools/
    web/        index.html: the editor, no server
    render/     PC build: WAV in → chain → WAV out
    vpedal/     PC build: audio interface in → firmware App → out, virtual controls
    plot.py     waveform + spectrogram, before/after
```

## Modules: the building blocks

Anything with parameters is a **Module** ([lib/Module.h](software/pedal/lib/Module.h)). There are three kinds:

| Kind | Signal | Examples |
|---|---|---|
| `Effect` | 1 in → 1 out, in place | Flinch, SoftClip, Tremolo, Detune, Chorus, Flanger, Rectifier, Gain, Lpf/Hpf/Bpf |
| `Source` | 0 in → 1 out | Oscillator (ring-mod carrier), Synth (plays the notes the pitch detector finds) |
| `Mixer` | up to 8 in → 1 out | sums up to eight signals (channels A-H) with a gain each; the chain sets how many: `Mixer mix("mix", 4)` (default 2) |

```cpp
// lib/params/ParamDesc.h
enum class Curve : uint8_t { Linear, Log, Stepped };

struct ParamDesc {
    const char* id;       // "duty": full id becomes "<instance>.duty"
    const char* name;     // "Duty", shown in the web app
    float       min, max, def;
    const char* unit;     // "ms", "%", "" ...
    Curve       curve;
    const char* const* labels;  // Stepped only: "1/4", "1/8", ...
};

// lib/Module.h
struct Context {          // filled in once per block by the engine
    float sampleRate;
    float bpm;            // from the one TempoClock
    float beatPhase;      // 0..1 within the current beat
};

class Module {
public:
    explicit Module(const char* name);                           // instance name: "flinch", "lpf2"
    virtual const ParamDesc* Params(size_t& count) const = 0;
    virtual void Init(float sampleRate) = 0;                       // before audio starts
    virtual void Update(const float* params, const Context&) = 0;  // once per block, values in Params() order
};

class Effect : public Module {
public:
    void Run(float* buf, size_t frames);                           // what the chain calls: applies on/mix
protected:
    virtual void Process(float* buf, size_t frames) = 0;           // what an effect implements: mono, in place
};
```

A module reads its parameter values as an array indexed by its own enum. It doesn't know where they come from: a knob,
an LFO, the web app or a preset. Footswitch actions that belong to an effect, like Flinch's freeze, are parameters too
(`flinch.hold`, 0 or 1). A footswitch is routed to them like any other source.

Each module has an **instance name**, which prefixes its parameter ids, so a chain can hold two of the same kind
(`lpf1.freq`, `lpf2.freq`).

Every `Effect` gets two parameters from the base class, so effects don't implement them:

- `<name>.on`: bypass, with a short crossfade. A bypassed effect isn't processed at all, so it costs no CPU.
- `<name>.mix`: dry/wet

The whole chain has the same, with a gain before and after it: `chain.on`, `chain.input`, `chain.mix`, `chain.output`
(`ChainFrame` in `Engine.cpp`). The envelopes and the pitch detector read the input before any of it.

Operations without parameters are plain functions in `lib/dsp/Blocks.h`: `Split` (copy one signal into two buffers)
and `Multiply` (sample-by-sample product, for ring modulation).

## Parameters and the mod matrix

**ParamRegistry** collects every slot's `ParamDesc`s at start-up, plus the global ones (`tempo.bpm`, `tempo.div`, ...).
Each parameter has a **base value** (set by the web app, a preset, or `set`). Ids are always `<effect>.<param>`.

**ModMatrix** is a fixed-size table of **16 routes**:

| Source | → Destination | Amount | Mode |
|---|---|---|---|
| `knob1` | `flinch.duty` | 1.0 | `abs` |
| `exp` | `flinch.mix` | 1.0 | `abs` |
| `lfoA` | `flinch.edge` | 0.4 | `offset` |
| `fs1` | `flinch.hold` | 1.0 | `abs` |
| `fs2` | `tempo.tap` | | `trigger` |
| `fs1` | `led.1` | 1.0 | `abs` |
| `beat` | `led.2` | 0 to 1 | `range` |

- **Sources:** `knob1`..`knob6`, `exp`, `fs1`, `fs2`, `tog1`, `tog2`, `lfoA`..`lfoH` (as many as the chain
  has: 4 unless it says, up to 8), `env1`..`env4` (the input envelopes, below: 2 unless it says, up to 4), `beat` (a short pulse on each beat of
  `TempoClock`), `engaged` (1 while `chain.on` is: the effects are on). Each produces 0..1 (toggles: 0
  left, 0.5 middle, 1 right; LFOs -1..1).
- **`exp` is calibrated per preset.** The raw ADC reading is mapped through the preset's heel/toe range
  (`exprange 0.05 0.92`) to 0..1 before it reaches the matrix, so a preset made for one expression pedal can
  have its range adjusted without touching its routes.
- **Modes:**
  - `abs`: the source sets the base value across the parameter's range. Amount scales the part of the range used; a
    negative amount turns it around (`route knob1 lpf.freq -1`: clockwise = darker). Or give the two ends, in the
    parameter's units: `route knob1 lpf.freq abs 300 3000` (knob down = 300 Hz, up = 3000; swap them to invert).
    Switch routes act when the switch moves. Knob soft takeover: when the value is outside the ends, the knob takes
    over at the nearer end.
  - `offset`: added to the base value, as a fraction of the range. This is how LFOs and expression sweeps work.
  - `range`: the source sweeps the parameter between two values, in the parameter's own units: an LFO's -1 and
    +1 (a knob's 0 and 1) land exactly on them (`route lfoA lpf.freq range 300 3000`). Applied on the audio side
    like `offset`; while routed it replaces the parameter's own value. `range <n> <lo> <hi>` moves a range
    route's ends in place (the web app's two-handle slider sends it while you drag).
  - **One sweep per parameter:** a parameter takes at most one `offset` or `range` route; a second is refused
    (`err lpf.freq is already swept by route 7`), since two would add up to nonsense. Knobs (`abs`) can still
    set its base.
  - `trigger`: fires on a rising edge. On `tempo.tap` it taps the tempo; on a parameter it flips it between its
    minimum and maximum (`route fs1 clip.on trigger` = a latching on/off switch), or between two values
    (`route fs1 delay.mix trigger 0.2 0.8`).
  - `long` and `double` (footswitches only): flip like `trigger`, on a long press (held for `longpress`
    seconds, 1.5 by default) or a double tap (two presses within `doubletap` seconds, 0.4). `abs` from a
    footswitch is "while held". One switch can carry several: flip a boost on each press and a second effect on a
    long press (the press still flips the first).
  - `range <n> <lo> <hi>` moves the ends of any route that has them (`range`, `abs`, `trigger`, `long`, `double`). `dump` prints a
    route with ends in that form, and one across the whole range in the short form (`route 2 knob1 lpf.freq 1 abs`).
- **Destinations** are any parameter, `tempo.tap`, or a part of the range that sweeps a parameter: `lpf.freq.lo` and
  `lpf.freq.hi` (its ends), or `lpf.freq.centre` and `lpf.freq.width` (the same ends as a middle and how far apart they are,
  0..1 of the parameter's travel). So with `route env1 lpf.freq range 300 3000`, `route knob5 lpf.freq.centre range 200 4000`
  moves the whole sweep with a knob, and an LFO on `.width` sets its depth. These routes are ranges themselves (no soft
  takeover: the knob's position counts at once), one per part, and what isn't driven stays as the range has it.
- **One control can drive several parameters**, each between its own ends, so one can go down as another goes up:
  `route knob4 od.drive abs 0 1` with `route knob4 od.level abs -5 -24`. Once the knob has taken over one of them,
  turning it 2 % takes over the others.
- **Footswitch behaviour** is a property of each route (its mode: flip, while held, long press, double tap), not
  of the switch. `mode fs1 latch` (a switch that latches for every route) is still read from older presets.
- **Footswitches never change presets.** Presets are loaded over UART only, so the footswitches are always free
  for the effect.
- **The LEDs are destinations, not fixed indicators.** `led.1` and `led.2` are global parameters (0..1) like any
  other, so a preset decides what they show: `engaged` (the effects are on), `beat` (tempo blink), a footswitch's state, an
  LFO, etc. Every chain starts with `engaged` on LED 1 and `beat` on LED 2.
  They're GPIO on/off today (lit above 0.5); with TIM3 PWM, which `main.cpp` already has placeholders for, the
  value becomes brightness and an LFO can fade them.

The work is split between the main loop and the audio interrupt:

- **Main loop, every 1 ms** (`App.cpp`): reads the knobs (smoothed over ~10 ms) and expression, footswitches and
  toggles into the matrix; `ModMatrix::ControlUpdate` applies the `abs` routes to the base values and fires the
  triggers. A knob ignores changes under 0.5 % of its travel (ADC noise).
- **Audio, every block** (`Engine::Process`): advances `TempoClock` (and later the LFOs), adds the `offset` routes
  to the base positions, smooths the result (one-pole, ~5 ms) so nothing zippers, calls `Update()` on each module,
  then runs the chain.

All of this works in **positions** (0..1 along each parameter's curve), so an offset of 0.5 sweeps half the knob's
travel on a log frequency just as on a linear mix. On/off and choice parameters jump instead of being smoothed. A
value set before the first block (setup, preset) is in place from the first sample.

**Soft takeover.** When a preset loads, a knob is reassigned, or a value is `set`, the knob's physical position won't
match the value. The knob's route stays inactive until the knob passes through the current value, so the parameter
never jumps. At power-up every route takes over straight away: the knobs and switches are the truth.

**Thread safety.** The main loop writes base values (single floats, atomic on the M7). Route edits are made on a
copy of the table and swapped in with one index write, so the audio side never reads a half-written route.

## Tempo and LFOs

- **TapTempo**: taps in, BPM out (today's moving-average-of-4 logic, from `main.cpp`). It knows nothing about footswitches.
- **TempoClock**: owns the BPM and a running beat phase. Anything tempo-synced reads from it.
- **Lfo** (`lib/mod/Lfo`): as many as the chain asks for (`CHAIN_LFOS`, 4 by default, up to 8), `lfoA`...,
  made in the chain's own file (`app/Modulation.h`) so unused ones aren't built. Each is a module with parameters `rate`
  (0.02..20 Hz), `sync` (off, or one cycle per 4/1 .. 1/16 at the tap tempo, triplets too) and `shape` (sine,
  triangle, square, saw-up, saw-down, random). A synced LFO counts beats from `TempoClock`, so it stays locked
  when you re-tap. Because the LFOs' settings are ordinary parameters, anything can modulate them, another LFO
  included: `route lfoB lfoA.rate range 0.2 4` makes lfoA speed up and slow down.

## Input envelopes

Input envelopes, `env1`, `env2`... (`lib/mod/Envelope`), are mod sources driven by what you play: two unless the
chain says (`CHAIN_ENVELOPES`, up to 4). They share one level detector, `detect` (`lib/mod/Detector`), registered
after the LFOs; a chain with no envelopes has no detector (or envelope code) at all. Each block,
the engine gives the detector the input before the chain runs; each envelope then reads the detector's
per-sample levels.

- **Detector** (`detect.window`, 1..50 ms). A sliding-window RMS of the input, taken from an IIR Hilbert pair:
  two allpass chains 90° apart, so i² + q² is a tone's amplitude at every sample. A plain x² window ripples when
  it doesn't hold whole cycles: ±0.85 dB on low E with a 5 ms window. This one reads a sine within ±0.1 dB from
  30 Hz to 12 kHz, even with a 1 ms window. The running sum is a double, so it doesn't drift. Levels are dBFS
  RMS: a full-scale sine reads -3 dB. It costs about 70 cycles a sample, which is why the envelopes share it.
  - `detect.reset` (`off`/`on`, default on): when either envelope fires, the window is emptied: the level drops
    to 0 and climbs back over `window` ms as it refills with what came after the trigger. While it refills, the
    envelopes don't re-arm (or the drop would re-arm them, and the note still sounding would fire them again).
  - `detect.floor` (-120..-40 dB, default -80; -120 = off): samples quieter than this count as silence, so hum
    and hiss add nothing to the level between notes.
- **On** (per envelope: `on`, `off`/`on`, default on). Off, an envelope ignores the input and outputs 0, so
  whatever it's routed to rests at that end of its range. The detector keeps running either way, so the
  Envelope tab still shows the input level.
- **Trigger** (per envelope: `level`, `rearm`). An envelope fires when the level rises through `level`, and
  re-arms once the level drops `rearm` dB below it, so a note's own decay can't fire it again. Checked every
  sample. If the level never falls under the re-arm line between notes, the envelope fires once and never again.
  The Envelope tab shows that line dashed.
- **Shape** (`attack`, `acurve`, `peak`, `hold`, `holdend`, `hcurve`, `release`, `rcurve`). From wherever the
  output is (so a retrigger doesn't click): rise to `peak` in `attack`, slide to `holdend` over `hold`, then fall
  from `holdend` to 0 in `release`. Attack, hold and release each have a curve: linear, fast, slow, s-curve (and for the
  hold `follow-trigger`, a plain on/off: at 1 for as long as the trigger is on, then the release). The
  hold curve defaults to linear, the straight slide it always was, so an envelope file without `hcurve` sounds as
  before (and loading a file in the web app puts a setting it doesn't name back to its default).
  Per sample an envelope only compares and counts (about 10 cycles); its curve is worked out once per block.
- **Modes** (`mode`). `shot`: the whole shape runs whatever the input does. `gate`: the output stays at `peak`
  while the input stays above the re-arm line, then slides to `holdend` and releases.
- **Retrigger** (`retrig`). `always`: a new trigger restarts the envelope from where it is. `when-idle`: the
  envelope can't interrupt itself; triggers before it has released to 0 are ignored. They're used up, not saved,
  so a note still sounding when it ends doesn't fire it.
- **Routing.** Output 0..1, routed like an LFO: `route env1 lpf.freq range 300 3000`, with the ends swapped to
  invert it.
- **Envelope files.** The settings above (`detect.window`, `detect.reset`, `detect.floor` and every `env1.*` / `env2.*`: calibration and shape)
  and `on`, aren't part of a chain's setup or of presets. They live in envelope files, `app/envelopes/<name>.cpp`
  ([app/Envelopes.h](software/pedal/app/Envelopes.h)), one `set` line each. Every chain names the file it starts with,
  `CHAIN_ENVELOPE(default);` after `kChainName`, and its lines run at start-up after the common setup and before
  `kChainSetup`. `list` prints it (`envelope default`). The routes from the envelopes stay with the chain and the
  presets, since they name the chain's own parameters. So a preset says *what* the envelopes move; the envelope file
  says *how they respond to the playing*, and can be calibrated once and shared by many chains. The web app's
  top bar's Envelope picker loads these files and the Envelope tab saves them; the chain editor picks one per
  chain.
- **Watch.** With `watch on`, the pedal sends `@env <loudest dB in the last 50 ms> <env1> <stage1> <env2>
  <stage2> ...`, a pair per envelope (stages: 0 idle, 1 attack, 2 hold, 3 release).
- **Render trace.** The render tool's status line, in `--trace-out` (a line per 24 ms) and `--live`, is `lfo lfoA=... lfoB=...` (the chain's LFOs), the swept
  parameters, `env1= stage1= ...` and `trace=<frames per point>:<levels>:<env1 values>:...`, a point per
  2 ms (`--live`: 1 ms), for the Envelope tab.
- **Shared files.** An envelope file holds settings for up to four envelopes; saving it from a chain with fewer
  keeps the others' lines, so chains sharing a file don't lose them.
- **History.** An earlier version had up to three trigger "layers" per envelope, with higher ones overriding
  lower ones. They were removed to keep it simple; two independent envelopes replaced them.

## Pitch detection

`lib/pitch/PitchDetector` finds the notes being played. A chain with pitch settings (`CHAIN_PITCH`) gets one
(`app/ChainPitch.h`, made in the chain's file like its LFOs): the audio interrupt only queues the input in an
85 ms ring; the main loop (`Engine::PitchUpdate`, from `App_Loop`; the render tool calls it after each block)
runs the analysis and publishes each frame's steady notes, which effects read through `Context::pitch`
(`lib/pitch/PitchFollow.h`). The **Synth** (`effects/synth`) plays them: one voice for a mono preset, one per note up
to `maxnotes` for a poly one, its level from each note's strength, its envelope its own or an input envelope
(`Context::sources`). Separately, the detector runs in the render tool (`--pitch`) and in the virtual pedal
(`tools/vpedal/LivePitch`: `pitch on <settings>` / `pitch off` on stdin, a `@pitch` line per frame back, on its
own thread) for the web app's Pitch tab, from a file or live. It takes one
input sample at a time and reports a frame every hop (10 ms by default): up to six notes, each a MIDI number and a
strength, the lead note, and the level. `Raw()` is what this frame found; `Held()` is that, steadied (a note shows
after `steady` frames in a row and goes after as many missed).

- **Decimation.** The input is low-passed (4th-order Butterworth) and decimated to the analysis rate, 12 kHz by
  default: the highest note expected, E6 at 1319 Hz, is far below 6 kHz, and every step is much cheaper.
- **One note** (`mode=mono`), three algorithms (`algo=`):
  - `peak` (default): the lowest strong peak of an FFT (within `peakdb` of the strongest), refined with YIN over a
    narrow range around its period. On the labelled recordings it finds the lowest note 85-87% of frames with no
    octave errors, for about 6 M operations a second (~4% of the STM32H7B0).
  - `yin`, `acf` (McLeod): every period clearer than `thresh` is a candidate. They follow the notes' common period,
    so on two notes or a chord they often report an octave or more too low (3% right on the recordings).
- **Chords** (`mode=poly`): harmonic summation (Klapuri, 2006) on a whitened FFT (`lib/dsp/Fft`), taking the best
  note and removing its harmonics until the next scores under `polythresh` x the first. Partials are stretched for
  string stiffness (`inharm`), the tuning follows the guitar (`autotune`, `tune`), a note whose fundamental is weak
  next to its harmonics is rejected (`fund`), and octaves of a found note are kept (`octaves`). About 9 M a second;
  F1 0.79 on the recordings (0.68 before these), the pitch classes 0.91.
- **Onsets** (`onset`, peak only): a 2 ms block more than `onset` dB above the loudest of the 4-18 ms before it
  starts a new note, and the peak analysis then looks only at the samples since (from 6 ms), not at the old
  note's tail in the window. Melodies: a new note is found ~10-15 ms sooner. `onset=0` turns it off.
- **Skew** (`skew`, peak only): the analysis window's peak, 0.5 (Hann) to 0.95 (weighted to the newest samples).
  0.85 follows fast playing better (new note found 72 -> 75% of the time, 80 -> 70 ms).
- **Out of tune.** One note reports a fractional MIDI number and rounds it, so a string up to ±50 cents off still
  reads as its note; the tuner shows the cents. Chords follow the guitar's overall tuning (`autotune`, within 50 cents of
  `tune`); strings out by up to ~15 cents from each other still match. The recorded guitar is 5-17 cents sharp,
  and each note's attack starts up to 25 cents sharper (a real glide: the high E starts near 400 Hz for ~17 ms).
- **Flash.** On the STM32H7B0 the detector and FFT are ~16 KB. To keep them in, nothing in the pitch path uses
  double maths or `atof` (each pulls several KB of libm/libc in), and set-up code is `PEDAL_COLD` (built for size,
  `lib/Module.h`).
- **CPU.** `PitchDetector::FrameOps()` estimates the work per frame; `bench pitch` (firmware built with
  `BENCH=1`) measures it. The analysis runs once a hop (10 ms), so on the pedal it belongs outside the audio
  interrupt. The detector is ~230 KB of RAM: create it with placement new in a zeroed buffer, as `app/Bench.cpp`
  does, or its defaults put the whole object in flash.
- **Settings** are a `PitchConfig`, set by name (`PitchConfig::Set`): mode, algo, rate, low, high, thresh, pick,
  gate, hop, steady, maxnotes, polythresh, window, peakdb, mwin, onset, skew, minclarity, tune, autotune,
  inharm, octaves, octratio, fund. The header has the details. Settings for each job are in
  `tools/pitch/presets.json` (see DEVELOPMENT.md).
- **Chord names are not the detector's job.** It reports notes and strengths; an effect decides what to do with
  them. The web app names chords with the tonal library ([tonaljs/tonal](https://github.com/tonaljs/tonal)).

## Live vs reflash

**Structure is code, settings are data.**

| Changed live (UART, presets) | Needs a reflash |
|---|---|
| Every parameter value | Which effects are in the build |
| Each effect's `mix` and `on` | Chain order and topology (series, parallel, dry path) |
| Knob / EXP / footswitch / toggle assignments | Buffer sizes (max delay time, Flinch history length) |
| LFO shape, rate, tempo multiple, depth | New parameters, LFO shapes or source types |
| Tap tempo, divisions | New protocol commands, footswitch behaviours |
| Saving and loading presets | Sample rate, block size, anything in `platform/` |

The chain is one file per build ([app/Chain.h](software/pedal/app/Chain.h)). It declares its modules, lists them so
their parameters are registered, and wires them together **in plain code**, so series, parallel and ring-mod structures
are all just a few lines:

```cpp
// app/chains/ringmod.cpp
static SoftClip   clip("clip");
static Oscillator carrier("carrier");
static Mixer      blend("blend");
static Lpf        lpf("lpf");
static Module* const kModules[] = { &clip, &carrier, &blend, &lpf };

void Chain_Process(float* buf, size_t n) {
    float wet[kMaxBlockFrames], car[kMaxBlockFrames];
    Split(buf, buf, wet, n);
    clip.Run(wet, n);
    carrier.Process(car, n);
    Multiply(wet, car, wet, n);         // ring mod
    blend.Process(buf, wet, buf, n);    // dry + wet
    lpf.Run(buf, n);
}
```

`make CHAIN=ringmod` picks the file (default: `flinch`). Every chain lives on `main` side by side; there's no runtime
routing engine. [app/Engine](software/pedal/app/Engine.h) runs the chain with no hardware, so the pedal and the PC
render tool share it.

## UART protocol

ASCII lines ending in `\n` over UART3, 115200 baud, through the ST-Link V3 virtual COM port (`/dev/ttyACM0`, `COMx`).
It's readable in any serial terminal, so every feature is tested by hand before the web app uses it.

- Each command gets zero or more data lines, then `ok` or `err <reason>`.
- Unsolicited lines (meters, button events) start with `@`, so they're easy to tell apart from replies.

```
> list
< param flinch.duty "Duty" 0.1 2.0 1.0 "" lin
< param flinch.div "Division" 0 6 3 "" step
< param flinch.mix "Mix" 0 1 1 "" lin
< source knob1 knob2 knob3 knob4 knob5 knob6 exp fs1 fs2 tog1 tog2 lfoA lfoB lfoC lfoD
< chain flinch
< ok
> get flinch.duty
< flinch.duty 1.25
< ok
> set flinch.duty 0.8
< ok
> route knob1 flinch.duty 1.0 abs        → assigns a route, replies with its index
< route 7 knob1 flinch.duty 1 abs
< ok
> unroute 0
> routes                                 → lists the table
> set lfoA.sync 1/2                      → LFOs are parameters: lfoA.rate, lfoA.sync, lfoA.shape
> route lfoA lpf.freq range 300 3000     → sweep a parameter between two values
> range 8 500 2000                       → new ends for range route 8
> route fs1 delay.on long               → flip on a long press (longpress 1.5: how long, in seconds)
> exprange 0.05 0.92                     → heel/toe calibration, saved in the preset
> sources                                → current value of every source
> source knob1 0.5                       → move a control by hand (render tool, web app)
> dump                                   → the whole state as commands (a preset): chain, bpm, set ..., routes, ...
> save 2  |  load 2                      → presets in flash (step 8)
> watch on                               → every 50 ms:
< @src 0.12 0.50 0.31 0.00 0.75 0.20 0.00 0 1 0.5 0   (knob1..6 exp fs1 fs2 tog1 tog2)
< @led 1 0
< @set flinch.duty 42                     (each parameter changed since the last one)
```

`list` matters most: **the web app builds its UI from the pedal's own description**, so a new parameter in an effect
shows up in the browser without changing the web app.

At 115200 baud (~11 KB/s) a 20 Hz meter line is a few percent of the link. If it gets tight, raise the baud rate in
`platform/Console`.

## Presets and storage

**A preset is a text file of protocol commands**: the output of `dump`.

```
chain flinch
bpm 120
set flinch.duty 80
set lfoA.shape triangle
set lfoA.sync 1/2
unroute all
route knob1 flinch.duty 1 abs
route lfoA flinch.edge range 1 6
exprange 0.05 0.92
```

A preset has no `detect.*`, `env1.*` or `env2.*` lines: those come from the chain's envelope file (see
[Input envelopes](#input-envelopes)). It keeps the routes from `env1`/`env2`. The web app drops those lines when it
saves a preset, and skips them when it loads an older one; `dump` itself still prints every parameter.

Loading a preset replays its lines through Remote. This means:

- one parser for live editing, presets, the web app's import/export and the PC render tool
- **presets survive chain changes**: lines naming parameters that no longer exist return `err` and are skipped, and new
  parameters keep their defaults
- you can read and edit presets in a text editor

Storage: the **last 8 KB flash sector (0x0801E000)** is reserved for presets. The linker script's `FLASH` length drops
from 128K to 120K, so code can never grow into it. Check that `make flash` only erases the sectors it writes, so a
reflash keeps the presets.

At power-up the pedal loads **the last preset loaded**, so it comes back exactly as you left it. Its slot number is
stored in the same sector.

Saving erases and rewrites the whole sector. The H7B0 has a single flash bank, so an erase stalls the CPU and the audio
glitches; **the output is muted during a save** (presets are saved between songs, not mid-note).

## Web app (`tools/web/`)

A page served by a small local helper, `serve.py` (Python standard library only). How it's organised for the
people using it (modes, the chain / preset / envshape / trigger files, what changes live) is in
[software/tools/web/WORKFLOW.md](software/tools/web/WORKFLOW.md). The page talks to the pedal
itself over the **Web Serial API** (Chrome or Edge). The helper does what a browser can't: read and write chain
files, run `make`/`make flash`, and run the render tool.

Its tests are `software/tools/web/test.sh`: the page's JavaScript under Node's test runner and `serve.py` under
Python's unittest, nothing to install (`--build` also builds firmware in a test workspace). Run them after changing
either.

- **Play**: a picture of the pedal (`img/pedal.png`, cut from `images/pedal_webapp.png` by `make_assets.py`) with
  live knobs, toggles, footswitches, LEDs and an expression slider; a slider for every parameter (built from
  `list`), each with its own route editor (LFO, envelope, or a pedal control between two values); the envelopes
  live; presets for the chain; tap tempo. Dragging a knob sets the parameter it's routed to; clicking a toggle or
  footswitch sends `source ...`, so the mod matrix on the pedal does the rest. The chain every tab works on is
  picked in the top bar.
- **Chain editor**: a node graph (modules, ×, mixers; an output can feed several inputs) that generates
  `app/chains/<name>.cpp`, with the graph saved in its first line so it opens again. Build and flash from the page.
  The module list comes from the effects' headers (name, groups, source, licence), so a new effect shows up without
  changing the page; it groups them by type or by source.
  Each module shows its worst-case CPU share and the inspector the chain's total against a budget (80% by
  default), from `tools/bench/cpu.json`: estimated on the PC (`tools/bench/bench.py`) or measured on the pedal
  (`bench fx`, the **Measure on pedal** button). The pedal's numbers win where both exist. **For** picks the
  hardware: v3.x (STM32H7B0, 280 MHz), v4.0 (GD32H7, 600 MHz, same cycles assumed) or this laptop; the pitch
  detector the chain declares counts too. The toolbar sets the chain's LFOs, envelopes and pitch preset
  (`#define CHAIN_LFOS / CHAIN_ENVELOPES / CHAIN_PITCH` at the top of the file, `app/Chain.h`); `list` reports
  them (`lfos 2`, `envelopes 1`, `pitch ...`) and the page shows only the chain's own.
- **▶** (header, Samples Mode): hear the chain and settings on the computer. One player for every screen. The
  helper renders the input through the chain (`/api/render`), unless nothing changed since the last time; a change
  made while it plays is rendered and takes over at the same position. With the audio comes a trace of what the
  engine did (`--trace-out`) and the notes the detector found, so the LFO meters, swept parameters, the Envelope
  graph and the Pitch tab follow the playhead. Hosted, audio is sent as Opus: the server renders in ~0.1 s, but its
  connection is slow. Before/After switches instantly.
- **Envelope**: calibrate the input envelopes. A scrolling graph of the input level (blue) with env1 (yellow)
  and env2 (red): their outputs, draggable trigger lines and dashed re-arm lines. It's fed by ▶ (a point
  per 2 ms) or by the pedal's `@env` (a point per 50 ms). Alongside: the detector window, each envelope's settings
  with a shape preview, and the routes from the envelopes (⇄ inverts one). `js/envelope.js` draws it.
- **Samples** (the tab `render` in the code): the input (a generator or a sample: the IDMT-SMT-GUITAR dataset,
  recordings, imports), recording from the virtual pedal, importing, and labelling for `tools/pitch/labels.json`
  over a zoomable waveform (`drawWave` in `js/audio.js`); the Play tab's chain and settings rendered over it, plus
  timed events; before/after playback, waveform and spectrum.
- **Play extras**:
  - A Tap tempo panel: BPM, a tap button or the T key, which switch taps, and a beat light.
  - `~` on a parameter sweeps it with a free LFO or an envelope (one sweep per parameter). Its slider then
    becomes two handles, sending `range <n> lo hi` while you drag.
  - Picking an LFO's sync moves its Rate to the speed it gives; moving Rate turns sync off.
  - Module sections fold.
  - A renamed module shows its class.
- **Offline**: with no pedal connected the page works on a model of a chain, filled by running `list` and `dump`
  through the render tool, so presets can be made and rendered with no hardware.
- **Presets** are `dump` output: plain command text, kept in the browser for now (flash storage is step 8),
  without the envelope settings.
- **Envelope files**: the Envelope tab loads and saves `app/envelopes/<name>.cpp` through the helper; the chain
  editor's Envelope picker writes `CHAIN_ENVELOPE(<name>)` into the chain.

The page only sends commands from the protocol above. Anything it does can also be typed in a terminal.

### Virtual pedal (`tools/vpedal/`)

The whole firmware `App` built for the PC with a different HAL: `Platform.cpp` (clock, controls, footswitch and
toggle reads, LEDs, relay, console over stdin/stdout), `AudioAsio.cpp` (Windows: an ASIO driver, the pedal in
its buffer-switch callback; the default, since WASAPI measured ~200 ms through a Focusrite driver and ASIO 5.6 ms),
`AudioMiniaudio.cpp` (separate capture and playback WASAPI/ALSA devices at 48 kHz with a ring buffer between them;
the pedal runs in the playback callback, in 12-frame blocks like the codec DMA) and `AudioNone.cpp` (silence, when the miniaudio submodule is missing).
`platform/Footswitch.cpp` and `Toggle.cpp` keep the debouncing; their pin reads are in `FootswitchPins.cpp` and
`TogglePins.cpp`, which only the firmware build compiles. Stdin `hw ...` lines set the virtual controls; everything
else is the normal UART protocol. The main loop runs `App_Loop` without a lock, as on the board, where the audio
interrupt can preempt it anywhere; only `AudioIO_Lock` sections keep the audio thread out. `serve.py` bridges it to the web app, which treats it as a second transport of
`PedalLink`. See DEVELOPMENT.md, "Virtual pedal".

## PC tools (`tools/render/`, `tools/plot.py`)

`lib/` + `effects/` + a chain file, built with the host `g++`:

```
render --chain flinch --preset my.txt --events events.txt in.wav out.wav
python tools/plot.py in.wav out.wav
```

`events.txt` scripts what a player would do (`1.0 fs1 down`, `1.5 knob2 0.7`, `0.0 tap 120`) through the same
mod-matrix sources. Use it to hear and see a change before flashing, and to test the fiddly parts (tap averaging, edge
fades, LFO sync) with exact timing.

## Resource budget

| Resource | Size | Notes |
|---|---|---|
| CPU | 280 MHz; **70,000 cycles per 12-frame block** | `CpuMeter` reports % used per block (DWT cycle counter); keep under ~70% |
| Flash | 128 KB, 120 KB for code | ~53 KB used today. **Most likely to run out first**: check `arm-none-eabi-size` after adding effects or DaisySP modules |
| RAM | 1 MB AXI + 128 KB + 32 KB + 128 KB DTCM + 64 KB ITCM | Flinch alone uses ~450 KB of buffers. Each effect's static buffers are listed in its header comment |

## Repository workflow

- **Every effect lives on `main`**, in its own folder, with its own chain file.
- **Branches are short-lived and for one change**: `feat/tap-tempo-lib`, `fx/flinch-edge-fade`. Merge them, then delete them.
- **One module per change.** The `.h` (the interface) is agreed first, then the `.cpp` is written.
- The `fx/test` and `fx/flinch` branches become the `selftest` and `flinch` chains, and are then retired.

## Roadmap

Each step leaves the pedal working.

| # | Step | Done when |
|---|---|---|
| 1 ✅ | Split `main.cpp` into `platform/` and `app/`, no change in behaviour | Flinch plays exactly as before; `Core/main.cpp` only calls `App_Init`/`App_Loop` |
| 2 ✅ | `lib/tempo`: TapTempo, TempoClock | Flinch takes its BPM from `TempoClock` |
| 3 ✅ | `Module`/`Effect` + `ParamRegistry`; port Flinch; `list/get/set/bpm` commands | Flinch is `effects/flinch/`, declares its params; chain file `flinch.cpp` |
| 3b ✅ | Blocks + Mixer, PC render tool (from step 9), first effects: SoftClip, Tremolo, Oscillator, Lpf/Hpf/Bpf | Each effect rendered to a WAV on the PC; filter responses plotted |
| 4 ✅ | `ModMatrix` with knob, EXP, footswitch, toggle sources, plus default routes; `route/routes/sources` commands (`app/Commands`, shared with the render tool) | Same behaviour as today, but driven by the table |
| 5 ✅ | Remote: `watch`, `dump` | Every command works from a serial terminal |
| 6 ✅ | `tools/web`: connect, sliders, routing table, live pedal view, chain editor, render with before/after | Reassign a knob from the browser |
| 7 ✅ | `Lfo` sources, `range` routes | An LFO at ½× tap modulates a Flinch param, phase shown live |
| 7b ✅ | Input envelopes: `Detector` + `env1`/`env2`, Envelope tab | A pick sweeps a filter; trigger lines set from the graph |
| 7c ✅ | Pitch detector (`lib/pitch`): YIN, autocorrelation, harmonic summation; Pitch tab | The page shows a scale's notes and strummed chords' names; no effect uses it yet |
| 8 | Presets in flash (`dump/save/load`) | A preset survives power cycle and reflash |
| 9 | `tools/render` events file + `plot.py` (basic render tool came in step 3b) | Render a WAV through `flinch` with an events file |
| 10 | `selftest` chain; retire `fx/test` and `fx/flinch` | Both branches deleted |

## Decisions

| Question | Decision |
|---|---|
| LEDs: fixed meaning or matrix destinations? | **Destinations** (`led.1`, `led.2`), set by each preset |
| How many LFOs and routes? | **4 LFOs** by default (each chain picks 0-8; envelopes 0-4), **16 routes** |
| Two sweeps on one parameter? | **Refused**: at most one `offset`/`range` route per parameter (they'd add up to nonsense). Knob `abs` routes can still set its base |
| Input envelopes? | **Two** (`env1`, `env2`), each with its own trigger and re-arm, sharing **one detector** and window. Multi-level layers were tried and dropped |
| Level detector? | **RMS over a Hilbert pair**: accurate at short windows, where plain RMS ripples |
| Presets selectable from the footswitches? | **No.** Presets load over UART only |
| EXP calibration per pedal or per preset? | **Per preset** (`exp range`, saved in the preset) |
| Code from other projects? | **Wrapped** where it takes and gives samples and nothing else, **rewritten** where it leans on a board or a framework; permissive licences (and LGPL) only, no GPL |
| Effects too big for the pedal? | **Kept**, for the virtual pedal and a bigger chip; the page says how far over 100% they are |
| Which preset loads at power-up? | **The last one loaded** (its slot number is stored with the presets) |
