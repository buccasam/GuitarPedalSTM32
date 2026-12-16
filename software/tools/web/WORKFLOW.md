# Web app workflow: modes, files and what goes where

How Denistone Pedal Creator, the web app, is organised for the people using it: what they choose, in what order, what each file holds,
what changes live and what needs Build + flash, and how the page keeps them from losing work. This is the design
the UI is being changed towards; where the app works differently today, [From today's app](#from-todays-app)
says what changes.

## The rule: one home for every setting

Every setting is edited in exactly one place, and saved in exactly one file. Anywhere else it appears, it is
shown read-only, with a link to where it's edited. If a setting seems to belong in two places, this document is
wrong and gets fixed first.

## The flow

1. **Mode**: how you hear the pedal. **Live pedal**, **Samples** or **Virtual pedal**.
2. **Hardware**: which pedal the chain is for (v3.x STM32H7B0 or v4.0 GD32H7): what fits on its CPU and flash.
3. **Chain**: the pedal's structure. Changing it needs a build (and, in Live pedal mode, a flash).
4. **Preset**: the sound. Everything here changes live.
5. **Triggers**: how the envelopes react to your instrument. Calibrated once per instrument, used by every chain
   and preset.

Steps 1 and 2 are chosen on the landing page, then switchable from the header (the chain from the Chain
screen's picker). Steps 3 and 4 are the main
work. Step 5 is set once and revisited when the instrument changes.

Everything is switchable at any time. A switch that would lose unsaved work asks first (see
[Unsaved changes](#unsaved-changes)).

## Modes

| | Live pedal | Samples | Virtual pedal |
|---|---|---|---|
| For | "I have the pedal ready: guitar, pedal and amp plugged in" | "I want to hear my pedal using audio samples" | "I want to hear my pedal through my audio interface and instrument" |
| Sound from | the pedal itself | the render tool on the server (or this PC, locally), from a sample or a generator | the pedal's firmware running on this PC, with the audio interface as its codec |
| Settings go to | the pedal, as UART commands over Web Serial | the render tool, with each request | the virtual pedal's console |
| A chain change needs | Build + flash | a build (seconds, automatic) | a build (seconds, automatic) |
| Knobs and switches | on the pedal and on screen, both ways: turning a real knob moves it on screen | on screen | on screen |
| Hosted site | yes | yes | no: it needs the computer's own audio interface |
| Needs | Chrome or Edge, the pedal on its ST-LINK | any browser | serve.py on this PC |
| Choosing it | looks for the pedal, and connects if the browser was allowed its port before | opens the Sample Selector | opens the audio interface box |
| Top right | **Pedal Detected** / **Pedal Not Detected** (or **Pedal Connected**), Connect | the sound playing (its name scrolls if long; click for the Sample Selector), ▶ / ⏸ (renders first if something changed: a spinner meanwhile), Before / After, volume | **Virtual Pedal: ON** / **OFF** (click to start or stop), Before / After, volume |
| Pitch Detection tests on | nothing yet: the pedal doesn't report the notes it hears (its settings still go into the chain) | the sound playing (Detect) | your instrument (● Listen), and Record |

Every screen follows the mode: there's no picking File or Live, or a sound to play, anywhere else. Pedal
detection: the helper lists the computer's USB devices for an ST-LINK (USB vendor 0483) every few seconds until
connected, opening nothing (`/api/pedal/detect`); on the hosted site only the ports the browser was allowed
count. Connecting asks the browser for the serial port (ST's devices only) the first time; after that it connects
by itself when the pedal is plugged in.

Every mode has the same pedal on screen, with knobs, toggles, footswitches and the expression pedal, to play
with the sound. Only where the commands go differs.

**Live pedal: the chain on the pedal.** The pedal runs whatever chain was last flashed. On connecting, the page
reads it. If the chain on screen differs from the flashed one, the header says so ("the pedal runs `flinch`;
`mychain` has changes: Build + flash") and the preset step works on the **flashed** chain until it's flashed,
so a slider never points at a parameter the pedal doesn't have. Any chain can be opened on the Chain screen while
connected (the pedal's is marked *on pedal*); a banner says the pedal still runs its own until Build + flash, with
Build + flash and Back to it. Disconnecting carries on offline with the chain on screen. Changes the pedal plays
but won't start with (a preset or triggers other than, or changed from, what was flashed) show **⚠ Reflash to
keep** in the steps row: Save, then Build + flash.

While a chain is being flashed, a wheel covers the page and no other screen can be opened. Then the page waits for the
pedal to say it runs the new chain, and shows its parameters, routes and start-up preset on every screen before it lets
go. A pedal that doesn't answer within 15 s gets a message on the Chain screen.

**⤓ Read from pedal**, on every screen (pedal or virtual pedal connected), goes back to what the pedal has after
too much fiddling. Every change already reaches the pedal as it's made, so that is what it starts with at power-up:
Triggers and Preset send `startup triggers` / `startup preset` (firmware: the start-up lines again, the triggers'
or the preset's part only), then read its settings back; Chain and Pitch Detection open the chain it runs again.
Unsaved changes get Save / Don't save / Cancel first, and a saved preset or triggers other than the start-up ones
a confirmation. Firmware older than the command says so: Build + flash once.

## Hardware

Asked in every mode, because it decides what fits: each module's CPU cost and the chain's total against the
budget, flash and RAM. In Live pedal mode the page should read it from the pedal and warn if it doesn't match
the choice; the firmware doesn't report its hardware yet (a line in `list` would do).

## What changes live, and what needs Build + flash

Checked against the firmware (December 2026):

| Needs Build + flash (the chain) | Changes live (the preset, the triggers) |
|---|---|
| The modules, their wiring and names | Every parameter value, each module's mix and on/off |
| How many LFOs (up to 8) and envelopes (0 to 4) | Routes: knobs, expression pedal, footswitches, toggles, LFOs, envelopes -> parameters; footswitch modes |
| Pitch detection: whether there is one, and all its settings (one note or chords, algorithm, range, tuning, speed). The firmware sets the detector up once, at start-up (`Chain_Pitch().Init(..., kChainPitch)`) | LFO shape, rate, sync, depth; tempo |
| What the pedal starts with at power-up: the start-up preset and triggers | Envelope shapes, what fires them, and triggers (`set envN.*`) |
| The hardware it's built for | Expression pedal calibration |

**The pedal doesn't keep live changes.** Until presets can be saved in the pedal's flash (ARCHITECTURE.md,
"Presets and storage", not built yet), a live change on the pedal lasts until it powers off. To keep it, the
preset and triggers are saved, and Build + flash makes them what the pedal starts with. The page says so when it
matters (see [Unsaved changes](#unsaved-changes)).

## Files

Four kinds, in a folder on the user's computer:

```
My pedals/
  chains/      mychain.chain
  presets/     mychain/  mypreset.preset   cleanswell.preset
  envshapes/   slowswell.envshape
  triggers/    telebridge.trigger
  samples/     riff.wav                    (your recordings and imports: sent to the server to play)
  builds/      mychain.hex  mychain.bin    (firmware from each build, to flash or keep)
```

Samples and builds are kept only in a folder: until one is chosen, imported samples stay on the server and
firmware is downloaded.

| File | Holds | Edited in | Copied into |
|---|---|---|---|
| `chains/<name>.chain` | the chain's graph (modules, wiring), pitch detection and its settings, how many LFOs and envelopes | the Chain step | - |
| `presets/<chain>/<name>.preset` | every parameter value, routes, LFO settings, tempo, expression calibration, **envelope shapes** (including each envelope's on/off) | the Preset step | - |
| `envshapes/<name>.envshape` | one envelope shape: attack, hold, release, their curves, peak, hold end, what the hold lasts, retrigger | the Preset step ("Save to library…") | presets, when applied |
| `triggers/<name>.trigger` | for each envelope: trigger level and re-arm, rise and rise time, and its level detector's window, floor and reset | the Triggers screen | - (it's used, not copied) |

**A preset is a complete sound, except for the triggers.** Shared with someone else, it sounds the same with
their instrument, because their triggers adapt it to their playing.

**Envelope shapes are copied, not linked.** Applying `slowswell` to env1 copies its settings into the preset;
changing them there changes the preset only. "Save to library…" writes a shape back to `envshapes/`. Linking
would bring back the problem of today's shared envelope files: tuning one sound quietly changes others.

**Triggers are calibrated once per instrument.** The trigger file loaded (Triggers & Envelopes, Trigger sub-tab:
Load) is the one for everything:
every chain and preset loaded uses it. Changing instrument means picking another trigger file, not editing
presets. A trigger file has a level and re-arm for each envelope, so "fires only on hard picking" is just an
envelope with a higher level: env1 fires on every note, env2 only above it. The levels stay absolute (dB):
relative levels would need a firmware change and add nothing this doesn't do.

### Triggers

Each envelope has its own trigger (`lib/mod/Envelope.h`). A trigger is **on** while its source is above a
threshold and **off** once it falls below the re-arm line under it; the envelope fires as it turns on (the rising
edge only) and can't fire again until it has gone off. What fires it (`envN.source`, the preset's) is the
instrument (`level`) or the expression pedal (`exp`: on past `explevel`, 0..1 after its heel/toe range, off 0.05
below that). For the instrument, `envN.measure` (the trigger file's) says what of its level (an RMS over the
envelope's window) counts:

| `measure` | On | Off |
|---|---|---|
| `level`: the level itself | it rises through `level` (-80..0 dB) | it falls `rearm` (1..10 dB) below that |
| `delta`: the change in level | it has gone up by `dlevel` (1..80 dB) since one window ago (a new note even over one still ringing) | it has gone down by `drearm` (-1..-80 dB) within one window |
| `level-or-delta` | either is on (OR) | both are off |
| `level-and-delta` | both are on (AND): a new note, only a loud enough one | either is off |

Each half has its own on/off, and neither can go off while the window refills after a reset. A steady note
keeps `delta` on (it hasn't gone down), so `drearm` wants to be small with a short window: a ringing string loses
well under 1 dB in 5 ms. Files from before `measure` (`rise`/`risetime`, `source rise`): `rise` is read as
`dlevel`, `risetime` is dropped, and the firmware reads `source rise` as the level with `level-and-delta`, which
is what it was.

Only the instrument sources read the input. Each envelope has its own level detector, so its window, floor and
reset can differ from the others' (one shared Hilbert pair does the expensive part once). What it draws once fired
is its shape; `holdby` says whether the hold lasts its own time (`time`) or as long as the trigger stays on
(`trigger`: the note sounding, or the pedal held down). For a plain on/off, `hcurve follow-trigger`: up to 1, 1 for
as long as the trigger is on, then the release (`peak`, `hold`, `holdend` and `holdby` grey out).

Where each setting lives:

| | Settings | |
|---|---|---|
| Trigger file (the instrument's) | `measure`, `level`, `rearm`, `dlevel`, `drearm`, `window`, `floor`, `reset` | the Triggers screen |
| Preset (what fires it) | `on`, `source`, `explevel` | the Preset screen: the picker on each envelope's row |
| Envelope shape (copied into presets) | `holdby`, `retrig`, `attack`, `acurve`, `peak`, `hold`, `holdend`, `hcurve`, `release`, `rcurve` | the Preset screen |

The trigger `level` is on the Preset screen too, with each envelope's settings. Changed there it's still the trigger
file's; a route on it (a knob as a gate's threshold: `route knob6 env2.level range -70 -20`) is the preset's, and wins.

Files from before (`set detect.window 5`, one detector shared by every envelope; `set env1.mode shot`/`gate`) are
read as each envelope's own `window`/`floor`/`reset` and `holdby time`/`trigger` (`js/files.js` `migrateLines`,
`serve.py` `migrate_env_lines`).

**Presets belong to a chain** (their folder), and still load on another chain: settings for modules that don't
exist there are skipped, which the firmware already does. Loading one on another chain shows a warning that
stays until the preset is saved for this chain: "`mypreset` was made for `otherchain`: some settings were
skipped, and the rest may not sound as intended". "New preset from…" uses this to start a new chain's preset
from another chain's.

**Names.** File names are lowercase letters, digits and `_`, safe on every system. A display name inside the
file ("Slow swell") is what the page shows.

### Formats

- `.chain`: JSON, the chain editor's graph (`nodes`, `wires`, `lfos`, `envelopes`, `pitch`), and what the pedal
  starts with (`startup`: the preset and trigger file last chosen at Build + flash). The server makes the C++
  from it (`js/chaingen.js`), as hosted mode already does.
- `.preset`, `.envshape`, `.trigger`: protocol commands, one per line, as `dump` prints them and the pedal
  takes them, with `#` comment lines at the top for the display name and, in a preset, the chain. Readable and
  editable in a text editor.
  - `.envshape` lines name no envelope (`set env.attack 20`); applying it to env2 makes them `set env2.attack 20`.
  - A `.preset` has none of the trigger file's settings ([Triggers](#triggers)).

### Where the folder is

Chosen once with the browser's folder picker (Chrome and Edge, which Web Serial needs anyway), and remembered.
The server keeps none of it: it gets the chain with each build or render request, and keeps only build
results to make the next build quick. Built-in chains, presets, shapes and triggers come with the app, are
read-only, and are saved under a new name when changed.

Run locally for development, the app also reads and writes the repository's own chains, as now.

## The page

### Landing page

Shown on the first visit, and from the header's mode switch:

1. Three cards, one per mode, with the sentences from the [Modes](#modes) table. Virtual pedal is greyed out on
   the hosted site, saying why.
2. Hardware: v3.x or v4.0.
3. The folder: "Choose your pedals folder", with what it will hold.

### Header

Two rows:

- **Session** (rarely changed): Mode · Hardware · Folder, then the mode's own controls on the right (Modes).
- **Steps**: **① Chain: mychain** → **② Preset: mypreset**, each with its state:
  - *unsaved changes* (a dot, as editors do)
  - *needs build* / *needs Build + flash* (the chain on screen isn't what's playing)
  - *built* / *on the pedal*

Clicking a step opens it. A step that can't be used yet is greyed out with the reason in words: the Preset step
before a chain is chosen. Build + flash doesn't need the pedal connected: run locally, the helper flashes through
the ST-LINK; on the hosted site with no pedal connected it becomes **Build + download** (a `.hex` to flash with
STM32CubeProgrammer).

### Steps and screens

| Screen | Edits | Shows read-only |
|---|---|---|
| **Chain** | the graph, LFO and envelope counts, pitch detection (with a test panel: the detector on a sample or live, the tuner, as the Pitch tab does now) | the CPU and flash budget for the hardware |
| **Preset** | parameters, routes, LFOs, envelope shapes, tempo, expression calibration; the pedal on screen | the triggers in use (a link to Calibrate…), the chain (a link to the Chain step) |
| **Triggers** | the trigger file: levels, re-arm, floor, window, with the scrolling level graph from today's Envelope tab | the envelope shapes of the preset loaded (to see what fires) |
| **Sample Selector** (top-bar button, Samples mode) | which sample or generator plays | - |

No setting is in two of these. Today's tabs map onto them as below.

## Unsaved changes

Three things can have unsaved changes: the chain, the preset, the trigger file. Each shows it in the header.

Before anything that would lose them (switching chain, preset, trigger file, mode or folder, or leaving the
page), the page asks, naming each: "Save `mypreset`?" with Save, Don't save, Cancel.

In Live pedal mode there's a second kind of loss: changes made live on the pedal and not flashed are gone at
power-off. When the preset or triggers differ from what the pedal starts with, the header says so, and leaving
the page offers Save and Build + flash.

## From today's app

| Today | Becomes |
|---|---|
| Top bar Chain picker | the Chain step |
| Top bar Envelope picker; envelope files (`app/envelopes/*.cpp`) holding trigger and shape together | the Triggers picker; each file splits into a `.trigger` (levels, re-arm, floor, window) and an `.envshape` per envelope |
| Chain editor tab | the Chain step |
| Pitch tab: detector presets and the test panel | the Chain step's pitch detection (the presets are "tracking modes", not presets) |
| Play tab: knobs, sliders, routes, presets | the Preset step |
| Envelope tab: level graph, triggers, shapes | the Triggers screen (graph, triggers); shapes move to the Preset step |
| Samples tab: input, render | the Sample Selector (a top-bar button in Samples mode); labelling recordings for `tools/pitch/labels.json` is a developer tool, local only |
| Presets kept in the browser's storage | `.preset` files in the folder |
| Chains, envelope files, pitch presets in the server's workspace | files in the folder; the server keeps none |
| A chain's "default preset" (`kChainSetup`) and `CHAIN_ENVELOPE` | the start-up preset and triggers, chosen at Build + flash. The Chain screen has no setup commands: a built-in chain's start-up lines become the preset `Defaults` (its start-up preset) when a copy is saved |
| Connect pedal / Virtual pedal buttons | the mode, then the connection in the header |

## Decided

- **A preset loaded on another chain:** a warning, not a list of what was skipped (see [Files](#files)).
- **The start-up preset and triggers** are chosen at Build + flash and remembered in the `.chain` file, so the
  next Build + flash offers the same ones.
- **Pitch range and tuning stay in the chain** (Build + flash), not the triggers: making them live needs a
  firmware change, not worth it yet.
- **Trigger levels stay absolute.** A second envelope at a higher level already gives "fires on hard picking".
- **Triggers fire on the rising edge only.** Falling-edge or both-edge triggers were left out as too much.
- **No `lfoshapes/` library** for now; LFO settings are in the preset. Easy to add later, like `envshapes/`.

## The tabs

The steps are document tabs under the header: **1 Chain** (a sidebar with three sections that fold away: **Select Chain**, the chains as a tree, your folders
first, then your chains in none, then the built-in ones, with Create New… and Create New Folder…; **Chain**, the
one on screen's name, folder, LFOs, envelopes and pitch detection; **Effects**, grouped by what they do, with a
search. The toolbar has Save, Undo changes, Show code, Build and Build + flash. While another chain loads the
graph says so rather than showing the old one, and if it doesn't load the old one comes back. Folders only sort
the list: a chain's folder is in its `.chain` file (`folder`), empty folders are kept in `chains/folders.json`,
and chain names stay unique across folders, since presets, builds and the firmware go by them. Click a block for its parameters and
their ranges in a panel below; Undo changes), **2 Pitch Detection** (follows the sound ▶ plays when the chain has it on; Detect tries it on one without; ● Listen with the virtual pedal; part of the chain: changed settings show
"not applied" until Apply to chain, then a save and build), **3 Triggers & Envelopes** (the level graph, with each envelope's trigger drawn as a dashed square wave over
the envelope it fires; the side panel's sub-tabs stay in view as it scrolls: **Trigger** is the trigger file, with Load / Save / Save as, and the
**Envelope Shape** sub-tab is each envelope's attack, hold and release, with Load / Save to the shape library. Each
sub-tab says where its changes go and whether they're saved: the trigger file, or the preset, and when the chain
starts with something else or needs Build + flash to start with the changes), **4 Preset** (Undo
changes), and, in Samples mode, the **Sample Selector** button in the top bar for what plays through the chain. Moving blocks around is not a change: it's kept when the chain is saved,
but doesn't count as unsaved work.

## Status (branch web-workflow)

Built: the landing page and two-row header with step states; the screens; the folder (or this browser's
storage until one is chosen) with chains, presets, triggers and envelope shapes as files, built-in ones read-only;
the trigger/shape split between the Triggers and Preset screens; per-envelope triggers fired by the instrument's
level, its change (delta), both (OR or AND), or the expression pedal, with the hold lasting its time or the trigger; Save / Don't save / Cancel before losing work;
the start-up preset and triggers chosen at Build + flash and kept in the `.chain` file; the server building the
user's chains from what the page sends (`/api/chain-cache`: hosted into the browser's workspace, locally into
`cache/user/`, never the repository).

Not yet:

- Built-in chains can't change what they start with: save one under a new name to choose its start-up preset and
  triggers.
- The pitch detection test panel still calls its settings "presets" (they're tracking modes) and keeps them on the
  server.
- Leaving the page in Live pedal mode warns (the browser's own prompt) rather than offering Save and Build + flash.
- The pedal doesn't report its hardware, so the header can't check it.
- The Triggers screen's graph shows one input level (the loudest of the envelopes' detectors), not each
  envelope's own when their windows differ, and doesn't draw the delta lines. The trigger's on/off comes with each point: a
  point every 2 ms from a sample, every 50 ms from the pedal (`@env`: the stage plus 4 while it's on).
- Routing a pedal control to a trigger level: trigger settings aren't on the Preset screen any more, so such a
  route is kept in presets that have one but can't be made from the page.
