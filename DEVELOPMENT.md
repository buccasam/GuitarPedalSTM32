# Development Notes

Notes for building, flashing and writing effects for this fork from Linux or Windows, without STM32CubeIDE.
See [README.md](README.md) for the hardware build and the original project docs.

## Setup

```bash
git clone --recurse-submodules https://github.com/buccasam/GuitarPedalSTM32.git
# or, in an existing clone:
git submodule update --init      # pulls DaisySP into software/deps/DaisySP
```

### Prerequisites

What each part needs:

| Tool | Firmware (`make`, `make flash`) | Render tool | Web app (`serve.py`) |
|------|:---:|:---:|:---:|
| Git (+ the DaisySP submodule) | ✓ | ✓ | ✓ |
| GNU `make` | ✓ | ✓ | ✓ (runs both) |
| [Arm GNU Toolchain](https://developer.arm.com/downloads/-/arm-gnu-toolchain-downloads) 13.2 (`arm-none-eabi-`) | ✓ | | for Build / Flash |
| OpenOCD 0.11+ and an ST-LINK V3 | flash only | | for Flash |
| Host C++ compiler with C++20 (`g++` 11+) | | ✓ | offline Play, Render, Listen, Envelope |
| Python 3.8+ (standard library only) | | | ✓ |
| [miniaudio](https://miniaud.io) submodule (`software/deps/miniaudio`) + an audio interface | | | for the 🎸 Virtual pedal |
| Chrome or Edge (Web Serial) | | | to talk to the pedal |

Fetch the submodules with `git submodule update --init` (DaisySP and miniaudio). The virtual pedal uses the same host
`g++` as the render tool; on Linux it also links `-lpthread -lm -ldl` (no extra packages).

The ST-LINK V3 goes on the 10-pin JTAG header, and the pedal must also be powered from 9 V.
`make_assets.py` (only when the pedal photo changes) also needs `pip install pillow numpy`.

### Ubuntu

```bash
sudo apt install git make g++ python3 openocd   # openocd's package includes the ST-LINK udev rules
sudo usermod -aG dialout $USER                  # serial port access for Web Serial / picocom; log out and back in
```
- Arm GNU Toolchain 13.2: download `arm-gnu-toolchain-13.2.rel1-x86_64-arm-none-eabi.tar.xz` and unpack it in `/opt`
  (`sudo tar -xJf <file> -C /opt`). The Makefile and `.vscode` configs expect
  `/opt/arm-gnu-toolchain-13.2.Rel1-x86_64-arm-none-eabi`; otherwise set `TOOLCHAIN=` on the make command line.
- Browser: Google Chrome (the `.deb`) or Edge. Snap Chromium can't open serial ports without extra `snap connect` steps.
- The ST-LINK's virtual COM port is `/dev/ttyACM0`.

### Windows

```powershell
winget install Git.Git ezwinports.make xpack-dev-tools.openocd-xpack   # make and openocd are added to the user PATH
winget install Python.Python.3.13 BrechtSanders.WinLibs.POSIX.UCRT     # Python, and MinGW-w64 g++ for the render tool
```
- Arm GNU Toolchain 13.2: unzip `arm-gnu-toolchain-13.2.rel1-mingw-w64-i686-arm-none-eabi.zip` to
  `%USERPROFILE%\tools\` and add its `bin` folder to the user PATH. The `.vscode` configs expect it there.
- Git for Windows at the default location (`C:\Program Files\Git`). The firmware Makefile and `serve.py` (which runs
  `render.sh`) both use Git's `sh.exe`, so everything works from PowerShell, cmd or Git Bash. Set `GIT_USR_BIN=` if Git
  is installed elsewhere.
- Python: the installer adds Python to the user PATH ahead of Windows' Store aliases, so `python` works, but it has no
  `python3`, which still opens the Microsoft Store. To use the commands in these notes as written, copy `python.exe` to
  `python3.exe` in the install folder:
  ```powershell
  Copy-Item "$env:LOCALAPPDATA\Programs\Python\Python313\python.exe" "$env:LOCALAPPDATA\Programs\Python\Python313\python3.exe"
  ```
  (or run `python ...` instead, or turn the aliases off in Settings → Apps → Advanced app settings → App execution aliases).
- Check from a new terminal: `python3 --version`, `g++ --version`, `make --version`, `arm-none-eabi-gcc --version`.
- The ST-LINK V3 driver installs automatically. Its virtual COM port shows up as `COMx` in Device Manager (instead of `/dev/ttyACM0`).
- Restart VS Code after installing, so it picks up the new PATH.

## Build and flash

From `software/stm32h7b0vbt6_guitar_pedal/`:

```bash
make            # build -> build/pedal.elf / .hex / .bin
make flash      # build, program, verify and reset via ST-LINK
make clean
```

The Makefile mirrors the CubeIDE Debug config (Cortex-M7, FPv5-D16 hard-float, C++ at `-O3`, `gnu++20`).
The CubeIDE project's `Source` and `util` folders are links to absolute Windows paths, so they won't resolve elsewhere.
If you use CubeIDE, point them at `software/deps/DaisySP/Source` and `software/util`.

## First-time board bring-up

These steps are only needed once on a new board.

1. **Flash write protection.** My STM32H7B0 shipped with sectors 4-15 write-protected, so the first flash failed with `WRPERR`.
   Clear it with:
   ```bash
   openocd -f interface/stlink.cfg -f target/stm32h7x.cfg \
     -c init -c "reset halt" -c "stm32h7x option_write 0 0x3c 0xffffffff" -c shutdown
   ```
   This only changes write protection. Read-out protection (RDP) is untouched.
2. **BOOT0 floats on this PCB.** Nothing is connected to pin 94, so after a power cycle the chip can start ST's ROM bootloader instead of your program.
   Point both boot addresses at flash so BOOT0 no longer matters. This is the same fix as the README's STM32CubeProgrammer steps:
   ```bash
   openocd -f interface/stlink.cfg -f target/stm32h7x.cfg \
     -c init -c "reset halt" -c "stm32h7x option_write 0 0x44 0x08000800" \
     -c "mdw 0x52002040" -c "reset run" -c shutdown
   ```
   The `mdw` readback should show `08000800`.
   - **Symptoms:** the program counter sits at `0x1FFxxxxx`, USART3 sends nothing (the bootloader takes over USART3 on PB10/PB11), and the 3V3 regulator stays cool (about 35 °C instead of about 60 °C).
   - **Persistence:** the setting is stored in the chip's option bytes, so it survives reflashing and flash erase. Each new board needs it once.
   - **Hardware fix:** a 10 kΩ resistor from BOOT0 to GND.

   The 3V3 regulator (TLV76733) drops 9 V to 3.3 V, so running at about 60 °C with the firmware active is normal.

## Debugging

**UART:** USART3 on PB10 (TX) / PB11 (RX) is wired to the ST-LINK V3's virtual COM port, which appears as `/dev/ttyACM0`.
The pedal firmware does not enable USART3 yet. To use it, enable it in the `.ioc` (or by registers), then open the port with
`picocom -b 115200 /dev/ttyACM0`. On Windows, use the VS Code **Serial Monitor** extension (`ms-vscode.vscode-serial-monitor`) on the ST-LINK's
`COMx` port at 115200. Flashing works with the port left open. Don't print from the audio callback; set a flag there and print from the main loop.

**GDB:**
```bash
openocd -f interface/stlink.cfg -f target/stm32h7x.cfg     # terminal 1
arm-none-eabi-gdb build/pedal.elf -ex "target extended-remote :3333"   # terminal 2
```
A quick health check is to halt and look at `pc`. A healthy board is somewhere in `main`'s loop (usually `HAL_GPIO_ReadPin`).
If `pc` is in `Error_Handler` or `HardFault_Handler`, something failed during init.

## VS Code

Open the repo root folder. The `.vscode/` folder provides:
- **IntelliSense** (`c_cpp_properties.json`): uses the same defines and include paths as the Makefile. Needs the Microsoft C/C++ extension.
- **Tasks**: Ctrl+Shift+B builds. Use Terminal → Run Task for **Flash** and **Clean**.
- **Debugging** (`launch.json`, needs the Cortex-Debug extension `marus25.cortex-debug`):
  - **Debug (OpenOCD, ST-LINK)**: builds, flashes, and stops at `main`.
  - **Attach**: connects to the running pedal without reflashing or resetting it.

  Use the Live Watch panel to see variables such as `controlSetting` update while audio runs.
  The peripheral register view uses the SVD file from STM32CubeProgrammer (`~/STMicroelectronics/STM32Cube/STM32CubeProgrammer/SVD/STM32H7B0x.svd`).

The toolchain path in these files is `/opt/arm-gnu-toolchain-13.2.Rel1-x86_64-arm-none-eabi`. Change it if yours is elsewhere.
Breakpoints that stop audio processing will glitch the audio, and `-O3` makes stepping jump around.
For a hard-to-follow function, add `__attribute__((optimize("O0")))` to it temporarily.

## Branch workflow

| Remote     | Repo                       | Use                    |
|------------|----------------------------|------------------------|
| `origin`   | `buccasam/GuitarPedalSTM32` | push here              |
| `upstream` | `GuitarML/GuitarPedalSTM32` | pull the owner's work  |

- `main` holds the board/tooling changes (Makefile, notes) on top of `upstream/main`. Sync it with
  `git fetch upstream && git rebase upstream/main`.
- Every effect lives on `main`, in its own folder. Branches are short-lived and hold one change
  (`feat/tap-tempo-lib`, `fx/flinch-edge-fade`): merge them, then delete them. See [ARCHITECTURE.md](ARCHITECTURE.md).
- To try an upstream effect: `git fetch upstream && git switch -c try-<name> upstream/<branch>`.
  Upstream still keeps one effect per branch, all in `main.cpp`.

## Writing an effect

Our code lives in [`software/pedal/`](software/pedal/), in layers. [ARCHITECTURE.md](ARCHITECTURE.md) has the full plan and
the roadmap; this is where things are today.

| Folder | What | Rule |
|--------|------|------|
| [`platform/`](software/pedal/platform/) | Audio I/O, codec, knobs (ADC), footswitches, relay, LEDs, UART console, timing | Only place that touches the hardware |
| [`lib/`](software/pedal/lib/) | `Module`/`Effect` interface, parameter registry, tempo, DSP building blocks (biquads, mixer, split/multiply) | No hardware: builds on a PC |
| [`effects/`](software/pedal/effects/) | One folder per effect or source of our own (Flinch, SoftClip, Tremolo ...), and one per project we ported effects from (`airwindows/`, `daisysp/`, `mutable/` ...: see [Porting an effect](#porting-an-effect)) | No hardware: builds on a PC |
| [`app/`](software/pedal/app/) | `chains/` (one file per build), `envelopes/` (input envelope settings a chain starts with), `Engine` (runs a chain), `Remote` (UART commands), `App.cpp` (hardware glue: footswitches, tap tempo) | Only `App.cpp` and `Remote.cpp` use `platform/` |
| `Core/` | CubeMX-generated init. `main()` calls `App_Init()` and `App_Loop()` | Don't add code here; regenerating from the `.ioc` is safe |

### Controls

| Control | In code | Notes |
|---------|---------|-------|
| Knob 1-6, expression | `Controls_Raw(0..6)` | Raw 0-65535, in ADC1 rank order. The app feeds them to the mod matrix as `knob1..6`, `exp` |
| Footswitch 1 | `Footswitch` with `FootswitchId::Fs1` | PC11 |
| Footswitch 2 | `Footswitch` with `FootswitchId::Fs2` | PA8 |
| LEDs | `Leds_Set(Led::Led1 / Led2, on)` | LED1 = PA11, LED2 = PA9 (board labels) |
| Relay | `Relay_Set(on, nowMs)` + `Relay_Update(nowMs)` | Relay PD0, mute PD2 |
| Toggles | `Toggle` with `ToggleId::Tog1 / Tog2` | SW1 PE9 / PA3, SW2 PE13 / PE11 (the schematic's UP / DOWN pins = left / right). Position 0 left, 1 middle, 2 right |

Effects never read controls. A chain's setup lines route them to parameters (`route knob1 lpf.freq`), and the routes
can be changed live over UART (`route`, `unroute`, `routes`, `sources`).

### Real-time budget

- 48 kHz. Each callback processes 12 samples, so it must finish in **250 µs**, or about **5,800 CPU cycles per sample** at 280 MHz.
  Going over gives clicks and dropouts.
- The audio callback runs in the SAI DMA interrupt. Don't block, print, or call HAL I2C/UART functions in it.
- Use `float` with `f` suffixes (`0.5f`, `sinf`). A bare constant like `0.5` is a `double`, which drags the whole expression into
  double precision. The FPU handles doubles in hardware, but they are slower and `sin()`/`pow()` on doubles are much slower than `sinf()`/`powf()`.
- Do expensive parameter maths, such as filter coefficients and `powf`, in the main loop when a knob changes, not per sample.
- To measure load, send `cpu` over UART: average and peak since the last `cpu`, in percent of the time available.
- `bench fx` (always built, ~2.6 KB) times each module of the flashed chain on its own, at its defaults and with each
  parameter at its min and max, and prints the worst case per module (`fx <name> max X.XX% (... <param> at max)`),
  plus the whole engine now and with every effect off (`base`). Each timed block runs with interrupts off, so expect clicks while it runs.
- The engine's own work, with nothing in the chain, is 17 % of the v3.x pedal (measured 2026-12-16, on `main` too), not
  the 2.2 % an early version had: that's the calibration the PC estimates still use.
- **Each effect's cost on the PC.** `python3 software/tools/bench/bench.py` builds every module into a PC bench,
  runs `bench fx` and scales the result to the pedal with the measured playground numbers (2.2% all off, 18.4% all
  on): about 20 pedal cycles per PC ns for effects, 3x for the engine's base work. It writes
  `software/tools/bench/cpu.json`, which the chain editor reads. These are estimates (±10-20%); the chain editor's
  **Measure on pedal** button runs `bench fx` on the connected pedal and stores the real numbers next to them
  (`bench.py --show` lists both). The budget is 80% by default (the rest is headroom for the main loop and spikes).
  A block goes to the DAC when the next one starts (`AudioIO.cpp`), so it has all of its 250 us: past 100 % it's late.
- **Flash and RAM.** `bench.py --sizes` links a firmware of every module to size each one; the chain editor adds them
  up, as percentages of the v3.x pedal's 128 kB and 1 MB, and the double-precision maths they share (`pow()` and `sin()`:
  10 kB) once. Within 3 kB of the real builds, on the safe side. Over 100% the chain can't be flashed.
- **The hardware the budget is for** (chain editor, **For**): v3.x (STM32H7B0, 280 MHz, the pedal as built),
  v4.0 (GD32H7, 600 MHz: the same Cortex-M7 core, so taken to need the same cycles; estimates until there is a
  board) or this laptop (the virtual pedal, one core). Each has its own budget. The pitch detector's share is
  from its operation count (~1.75 cycles each), worked out with a short render of its settings.

### Memory

| Region | Size | Use |
|--------|------|-----|
| Flash | 128 KB | Code; the default delay/reverb uses about 56 KB |
| AXI SRAM `RAM` @ `0x24000000` | 1 MB | Globals/`.bss` by default. The delay/reverb uses about 478 KB, mostly delay lines and the reverb |
| `RAM_CD` @ `0x30000000` | 128 KB | `.audiobuffer` section, non-cacheable (MPU). DMA buffers live here |
| DTCM | 128 KB | Fastest RAM, currently unused. Needs a linker-script section before you can place buffers there |

- Large buffers (delay lines, loopers) are plain globals, e.g. `DelayLine<float, 48000> d;`.
  Store samples as `int16_t` to halve RAM, as `ReverbSc16` and the delays here do.
- `make` prints the `text`/`bss` sizes. `arm-none-eabi-nm -SC --size-sort build/pedal.elf | tail` shows the biggest symbols.
- Don't use `new`/`malloc` or `std::vector` for audio buffers. The heap is tiny.

### Trying effects on the PC

`software/tools/render/render.sh` runs a chain over a WAV file with the same code as the pedal, so you can hear and
measure a change before flashing. It needs `g++` and `make`.

```bash
cd software/tools/render
./render.sh flinch --list                                   # the chain's parameters
./render.sh flinch --bpm 120 --at 1 "set flinch.hold 1" --at 3 "set flinch.hold 0" my_di.wav out.wav
./render.sh flinch --set "flinch.div 1/8" gen:pluck out.wav  # generated input, no recording needed
./render.sh tremolo --at 1 "source knob1 0.9" --at 2 "source fs1 1" gen:pluck out.wav  # turn a knob, press FS1
```

`--cmd "<command>"` runs any UART command before starting, `--set "<id> <value>"` is short for `--cmd "set ..."`, and
`--at <seconds> "<command>"` runs one part-way through. The knobs and switches start at 0 and do nothing until a
`source` command moves them; knob routes then use soft takeover, as on the pedal. Inputs can be a WAV (16/24/32-bit,
first channel used), an MP3 or FLAC, or a generator: `gen:pluck`, `gen:sine:440`, `gen:sweep`, `gen:noise`,
`gen:impulse`, `gen:chords` (strummed C, Am, F, G7, Cmaj7, Em, D, E7, one a second). See the top of
[render.cpp](software/tools/render/render.cpp) for all options.

The pitch detector (`lib/pitch`) runs in the render tool too, over the input (or with `--pitch-of out`, the
chain's output), and writes the notes it finds as JSON:

```bash
./render.sh rectifier --pitch "mode=poly rate=12000 polythresh=0.3" --pitch-out notes.json gen:chords out.wav
./render.sh rectifier --pitch "mode=mono algo=peak low=40 high=88" --pitch-out notes.json my_scale.mp3 out.wav
```

**Scoring the detector.** `tools/pitch/eval.py` runs the render tool over the labelled recordings in
`samples/recordings` (the notes in each are in `tools/pitch/labels.json`) and scores each setting: for one note,
how often the lowest note is found, octave errors and latency; for chords, precision, recall, F1, exact frames and
latency. It also estimates the CPU share on the STM32H7B0 (280 MHz) and a GD32H7 (600 MHz). Results are cached in
`tools/pitch/cache` (git-ignored).

```bash
python3 software/tools/pitch/eval.py                                   # the standard settings
python3 software/tools/pitch/eval.py -c try:"mode=poly polythresh=0.2" --why   # one setting, and what it missed
```

**Measuring it on the pedal.** `make BENCH=1` adds a `bench pitch [settings]` command on the UART: it runs a second
of a synthetic chord through the detector with interrupts off and prints the CPU share, the cycles per second of
audio and the slowest frame. It costs ~34 KB of the 128 KB flash, so it is off by default, and only a
single-effect chain fits with it (flinch: 130.5 of 131 KB; playground and softclip don't). The virtual pedal always
has it (timed on the PC, so only a rough guide).

**Presets.** `tools/pitch/presets.json` holds the settings for each job, with what they scored on the recordings:
built-in ones (one note fast / light, lowest or strongest note of a chord, chords, chords more complete, tuner) and
any saved from the Pitch tab. `eval.py` with no `-c` runs the built-in ones plus a few to compare against.

**Labels.** Each recording's segments in `labels.json` are keyed by its path under `samples/` (`recordings/` left
out): `on`/`end` in seconds, `notes` played, `optional` notes that may ring on (no credit, no error), and `approx: 1`
for an onset estimated without a clear attack. Add and edit them in the web app's Samples tab.

### Web app

```bash
python3 software/tools/web/serve.py            # then open http://localhost:8000 in Chrome or Edge
python3 software/tools/web/serve.py --samples ~/my_wavs   # other sample folders (default: ../IDMT-SMT-GUITAR_V2)
```

- **Envelope** (top bar, next to Chain): the envelope file in use. Picking one puts its detector and envelope
  settings in place now (a setting the file doesn't name goes back to its default). It follows the chain: a new
  chain shows the file it starts with. Save it from the Envelope tab.
- **Chain** (top bar): the chain every tab works on: Play, the chain editor, Envelope and Render. Offline it loads
  that chain's model; with the virtual pedal it restarts it on that chain. A connected pedal runs the chain flashed
  on it, so the picker shows that one and is locked (Build + flash to change it). Saving a chain in the editor
  picks it.
- **Play**: "Connect pedal" picks the ST-Link's serial port. Without a pedal the page works offline on the chain
  picked in the top bar (same code, run on the PC). The layout:
  - Left, the pedal: drag knobs, click toggles, hold footswitches. The **EXP** slider on its left is the expression
    pedal (heel at the bottom). Under it: the footswitches' long-press time (1.5 s) and double-tap window
    (0.4 s), the expression calibration (raw heel and toe readings), and "Unroute knobs", which helps while the knobs aren't fitted (unconnected ADC inputs float and
    would keep taking over).
  - **Presets**: a list of this chain's presets (kept in the browser): Load, Save (over the selected one), Save as,
    Edit, Download as `.txt`, Import, Delete, and **★ Make default**: the chain starts with that preset. Its
    commands (less the envelope settings and any value that is the default anyway) replace the chain's setup
    commands in `app/chains/<chain>.cpp`, hand-written chains included; the list marks it ★ default. The pedal
    starts with it from its next Build + flash (offered straight away when a pedal is connected).
    Loading a whole preset (one that starts its routes over with `unroute all`, as saved ones do) puts any
    parameter it doesn't name back to its default: a setting added since it was saved (`clip.bias`) starts neutral.
  - **Tap tempo**: BPM, a Tap button (or T), and the switch that taps it on the pedal.
  - **Parameters**, across both columns. The button at the end of each row (⇢ when nothing drives it) opens its
    route: **None**, **LFO** (which one, and the two ends it swings between), **Envelope** (env1 or env2, the value
    at rest and at peak), or **Pedal control**: a knob, the expression pedal, a footswitch (flips on each press,
    while held, long press or double tap: each route on a switch picks its own) or a toggle, between two values (knob down / up, heel / toe, toggle left / right; ⇄
    swaps them). A route with ends shows as two handles on the parameter's slider, with a dot where it is now.
    Under **Input envelope**, live as you play whether or not anything is routed: the input level (with each
    envelope's trigger level marked), then each envelope's on/off, a bar that fills as it rises, its stage and
    what it drives (`lpf.Q`). Below, **Detector / Envelope 1 / Envelope 2 settings** fold out, each setting with
    its own ⇢: an LFO or a pedal control can sweep it (a knob on the trigger level, an LFO on the release). These
    routes are range routes, kept in presets; the settings' own values stay in the envelope file, edited in the
    Envelope tab. An envelope can't drive envelope settings.
  - Messages and errors pop up in the bottom right corner (and go to the browser's console).
- **Chain editor**: shows the chain picked in the top bar (a hand-written one opens as a copy; New starts a fresh
  one), add modules from the left, wire outputs to
  inputs (a Mixer has eight, A-H: wire the ones you need, and it gets a gain for each up to the last one wired, plus a master),
  name the modules (click a module and type, or click it again: two filters can be `bass` and `treble`, giving
  `bass.freq` and `treble.freq`, grouped under those names in Play; ✕ or Delete removes it), write the setup
  commands, then Save / Build / Build + flash. The side panel shows the selected module: what it does and its
  parameters (once the chain is saved and picked in the top bar); click a parameter to add a `set` line for it to
  the setup commands. It writes `software/pedal/app/chains/<name>.cpp`.
  - **LFOs / Envelopes** (toolbar): how many the chain has, up to 8 and 4 (4 and 2 by default). Only those are
    built into the firmware: unused ones take no flash, RAM or CPU (no envelopes: no level detector either,
    10 KB of RAM). A setup line using one the chain doesn't have is flagged.
  - **Pitch** (toolbar): the pitch detector preset the chain runs with (Pitch tab presets), or Off. With one, the
    chain gets a pitch detector for a **Synth** to follow; Off builds none in. Its CPU counts in the budget, and
    the Pitch tab offers it as "Chain <name>".
  - **Synth** (palette, a source like the Oscillator: mix it with the input through a Mixer): plays the notes
    found. One note (a mono preset) gives it one voice, following the note's exact pitch; chords (a poly preset)
    a voice per note, up to the preset's Most notes. Settings: wave (sine, triangle, square, saw up / down), octave
    (-2..+2), gain (each voice's level is its note's strength from the detector, times this), and the envelope:
    **own** (attack, hold after the note goes, release) or an input envelope (env1...) from the Envelope tab, so
    it follows the guitar's own level; then attack, hold and release grey out in Play. ~1.5% of the STM32H7B0 per
    voice. On v3.x a Synth chain is about 115 KB of the 128 KB flash (the detector is ~16 KB): room for a mixer and
    a few small effects.
  - **CPU** (side panel): each module's worst case and the total, for the hardware picked under **For**.
- **🎧 Listen** (top right): plays the input chosen in the Samples tab on a loop through the Play tab's chain and
  settings, on this computer, and keeps up with every change you make (about 0.3 s behind). Before/After
  switches instantly. This is the pedal's code running on the PC, not audio from the pedal.
- **LFOs**: press `~` on a parameter to sweep it with a free LFO (press it again to stop). The slider then
  has two handles: where the sweep starts (hollow, the LFO at -1) and ends (filled, at +1); the white dot is
  where it is now. Set the LFO's rate, sync and shape under LFOs. One LFO per parameter. An LFO's rate can
  itself be routed from another LFO.
- Parameter sections fold (click the header; remembered per chain). LEDs are at the bottom, folded.
- **Envelope** tab: calibrate the two input envelopes (`env1` in yellow, `env2` in red).
  - **Input:** the graph shows the input level, from 🎧 Listen with a sample (the Samples tab's input; the IDMT
    dataset has real playing) or from the connected pedal.
  - **Lines:** each envelope has a trigger line (drag it) and a dashed re-arm line under it. The level must fall
    below the re-arm line between notes.
  - **On** (top of each envelope's settings): turns the envelope off or on (`env1.on`, saved in the envelope
    file). Off, it ignores the input and outputs 0, so what it's routed to rests at that end.
  - **Env 1 / Env 2** (graph header): only show or hide each envelope and its lines on the graph (remembered in
    the browser); they don't turn it off.
  - **Settings:** on the right are the shared detector (RMS window, reset after a trigger, floor), each envelope's trigger, re-arm, mode and shape (attack
    to peak, hold sliding to hold end, release) with a preview, and Retrigger: `when-idle` stops an envelope
    interrupting itself.
  - What the envelopes drive is set in Play, on each parameter (⇢ → Envelope), not here.
  - **Envelope file** (top right): the envelope settings are saved in their own files,
    `software/pedal/app/envelopes/<name>.cpp`, not in presets. The **Envelope** picker in the top bar puts a file's
    settings in place now; **Save** / **Save as…** here write the current ones. Each chain starts with the file it names (the chain editor's **Envelope**
    picker), so a saved change reaches the pedal at that chain's next Build + flash. Presets keep only the routes
    from the envelopes (what they move), and skip any envelope settings an older preset has.
- **Pitch** tab: try the pitch detector. It isn't wired to any effect yet.
  - **Presets** (top): settings for a job (single notes, the lowest or strongest note of a chord, chords, tuner),
    with what each scored on the labelled recordings. Pick one, change what you like (the picker then shows
    "your settings"), **Save as…** to keep it in `tools/pitch/presets.json`; ✕ deletes your own (not the built-in ones).
  - **Source:** **File** runs it through the render tool on the Samples tab's input (no guitar needed).
    **Live** follows what you play: start 🎸 Virtual pedal (top right), then press **● Listen**. The virtual pedal
    runs the detector on its interface input and sends a reading every hop; changing a setting restarts it with
    the new one. The roll then shows the last 10 seconds.
  - **Tuner** (One note, under the settings): the nearest note and how many cents off it, green within 5.
  - **Settings** (left): one note (YIN or autocorrelation) or chords (harmonic summation), the analysis sample rate,
    the lowest and highest note expected (presets for bass and guitar), the threshold, which note leads (lowest or
    strongest), the gate, how often it updates and how many steady readings a note needs. Remembered in the
    browser. **Detect** runs it through the render tool; the line under it says what it costs.
  - **Display:** a keyboard and a fretboard (guitar or 5-string bass) light up the notes at the play position,
    the lead note in amber, with the chord name above. Underneath, every reading over time; in File mode, click
    it to jump there, and Play / loop plays the input in step with it.
  - **Chord names** come from [tonal](https://github.com/tonaljs/tonal) (MIT), vendored as
    `software/tools/web/vendor/tonal/tonal.min.js` (v6.19.1). The detector only reports notes and strengths; the
    page names the chord, dropping the one or two weakest notes if tonal can't name them all.
- **Tap tempo** (Play, top right): BPM, a Tap button (or press T) and which switch taps the tempo on the pedal; the
  light blinks on the beat. Picking an LFO's sync moves its rate to the speed the tempo gives; moving the rate
  turns sync off again.
- **Samples**: the input every tab uses (a generator or a sample), and where samples are recorded, imported and
  labelled.
  - **Import…** copies WAV, MP3 or FLAC files into `samples/imported/` (git-ignored).
  - **● Record** (with 🎸 Virtual pedal on): records the interface input, dry, to `samples/recordings/<name>.wav`
    (a name already used gets `-2`...). Next to it, `<name>.pitch.txt` keeps the pitch settings and readings shown
    meanwhile. The recording is then picked, ready to label.
  - **Render**: the Play tab's chain and settings over the input, with optional timed events
    (`1.5 set flinch.hold 1`), then before/after waveforms and spectra. Before/After switches instantly while
    playing (or press `a`); space plays. Picking a sample shows it straight away, before any render.
  - **Waveform:** the wheel zooms in on the pointer (down to single samples), Shift+wheel scrolls, − / + / Fit;
    drag to select a span, click to play from there. Zoomed in, the view follows the playhead.
  - **Labels** (what is played where, for scoring the pitch detector): the sample's labels show as bands on the
    waveform; click one to edit it. Drag a span, type the notes (`E2 B2 E3`) and any optional ones, **Add**,
    then **Save labels** (to `tools/pitch/labels.json`). **Suggest** fills in the notes the chord detector holds
    over most of the span: check them by ear.

The helper only listens on 127.0.0.1. Rendered files go to `software/tools/web/cache/` (ignored by git). If the
pedal photo changes, run `make_assets.py` (needs Pillow and numpy) to cut the parts out again.

### Virtual pedal (play your guitar through the firmware)

`software/tools/vpedal/` builds the real firmware `App` (the same `app/`, `lib/`, `effects/`, chain and envelope files
that get flashed) for the PC, swapping only the HAL: audio comes from your audio interface, and the knobs, toggles,
footswitches and LEDs are virtual. Footswitch holds, tap tempo, soft takeover, smoothing and the 12-sample block size
all behave as on the pedal, because it is the same code.

From the web app: click **🎸 Virtual pedal**, pick the chain, the driver (on Windows, the interface's ASIO driver
when it has one: it's picked by default), the channel the guitar is on and an input gain. With Windows audio instead,
pick the input and output devices too. The page then talks to it exactly as it would
to a pedal on USB (presets, watch, the scope, the pedal view), and the knobs, toggles and footswitches on the pedal
photo move the virtual hardware. Before/After is the bypass switch; the volume slider is the output level.

From a shell:

```
software/tools/vpedal/vpedal.sh tremolo --list-devices
software/tools/vpedal/vpedal.sh tremolo --asio 2 --channel 1 --gain 6     # ASIO driver 2
software/tools/vpedal/vpedal.sh tremolo --in 1 --out 0 --channel 1        # Windows audio (WASAPI)
```

Options: `--asio N` (an ASIO driver from `--list-devices`: input and output both), `--in N`, `--out N`, `--channel N` (input channel, from 1), `--period frames`,
`--gain dB`, `--volume 0..1`, `--shared`, `--measure-latency`. Stdin takes the normal UART commands plus `hw` lines that move the hardware:
`hw knob1..6 0..1`, `hw exp 0..1`, `hw fs1|fs2 down|up`, `hw tog1|tog2 0|1|2`, `hw gain dB`, `hw volume 0..1`,
`hw bypass 0|1`; `quit` exits.

**Measuring the real latency.** The header's figure is only the PC's buffers; the interface's driver, USB and
converters add their own, which only a loop through a cable shows. Turn Direct Monitor off and the speakers down,
plug an output (e.g. line out 1) into a free input (line level, gain low), then:

```
software/tools/vpedal/vpedal.sh flinch --asio 2 --channel 1 --measure-latency
```

It sends a short click every second instead of running the pedal, and prints `latency out->in 11.2 ms ...;
playing through the pedal: ~12.0 ms` for each one that comes back. At start-up it also prints what the drivers
report for each stream. Under ~12 ms feels immediate; over ~20 ms feels like a delay.

Latency, measured through a cable on a Scarlett Solo 2nd Gen at 48 kHz:

| Driver | Round trip |
|---|---|
| ASIO, 32-sample buffer | **5.6 ms** |
| Windows audio (WASAPI), exclusive | ~207 ms |
| Windows audio (WASAPI), shared | ~270 ms |

The Windows path's own buffers were only ~8 ms of that: Focusrite's driver adds the rest below WASAPI, whatever its
buffer setting. So on Windows use the **ASIO** driver: the virtual pedal runs in the driver's callback at the buffer
size set in the interface's control panel (Focusrite Notifier: 32 here), with nothing queued in between. The header
shows the driver's reported latency. ASIO comes without the Steinberg SDK: `tools/vpedal/AudioAsio.cpp` declares the
interface itself and finds drivers in the registry.

Windows audio stays for interfaces without ASIO. Its exclusive mode needs the interface to itself: the page closes
its own audio first (Listen, Render playback) and Listen stays off while it runs, but another program using the
interface makes it fail with "the interface is in use". Shared mode lets other programs play too but adds ~50 ms, so
it's never picked on its own. On Linux, miniaudio uses ALSA/PulseAudio/JACK.

With the virtual pedal on, the Play tab looks as it does offline, and the Chain picker in the top bar restarts the
virtual pedal on another chain with the same interface settings.

The input and output are two streams, each on its own thread, with a small ring buffer between them: the output side
keeps a margin of 32 frames in it, grows it if it ever runs dry, and skips whatever builds up beyond it, so the
latency stays put. Every second that something goes wrong it prints `@audio exclusive latency 8.9 ms underruns 0
drops 0 overflows 0 load 3%` (underruns: dropouts; drops: skips to keep the latency down; load: the pedal's peak
time per buffer). `VPEDAL_DEBUG=1` prints it every second, with frame counts.

Without the miniaudio submodule it still builds, with silent audio (`AudioNone.cpp`), so the controls can be tested.

How it fits: the pin reads from `platform/Footswitch.cpp` and `Toggle.cpp` moved to `FootswitchPins.cpp` and
`TogglePins.cpp`, so the PC build keeps the debouncing and replaces only the reads (`tools/vpedal/Platform.cpp`).
`serve.py` runs the exe and bridges it to the page (`/api/vpedal/start|stop|send|events|devices`).

### Chains

Each file in [`software/pedal/app/chains/`](software/pedal/app/chains/) is one build. Pick it with `make CHAIN=<name>`
(default `flinch`), e.g. `make flash CHAIN=playground`.

| Chain | What | FS1 | Knobs 1-6 | Left toggle |
|-------|------|-----|-----------|-------------|
| `flinch` | Flinch stutter | Hold = stutter | duty, div, edge, mix | - |
| `softclip` | SoftClip | Effects on/off | drive, hardness, level | - |
| `tremolo` | Tremolo (`trem.sync` locks it to the tap tempo: 1/4, 1/8T, ...) | Effects on/off | rate, depth | shape |
| `detune` | Detune: copies a few cents up and down (micro-pitch doubling) | Effects on/off | cents, delay, mix, window | - |
| `chorus` | Chorus: 1-3 swaying delayed voices (`chorus.sync` locks the sway to the tap tempo) | Effects on/off | rate, depth, delay, mix | voices (1, 2, 3) |
| `flanger` | Flanger: swept short delay with feedback (`flanger.sync` locks the sweep to the tap tempo) | Effects on/off | rate, depth, delay, feedback, mix | - |
| `rectifier` | Rectifier: full-wave octave-up fuzz (`rect.octave down` for octave down), with rounding, invert and low-passes. No knobs routed | Effects on/off | - | - |
| `ringmod` | Guitar x oscillator, mixed with dry (Split, Multiply, Mixer) | Effects on/off | carrier freq, shape, dry, wet | - |
| `filters` | HPF -> BPF -> LPF | Effects on/off | lpf freq, q, hpf freq, q | lpf slope |
| `playground` | SoftClip -> Tremolo -> HPF -> BPF -> LPF, all off at start: turn them on with `set clip.on 1` etc. | Effects on/off | clip drive, trem rate, depth, hpf freq, lpf freq, q | - |

The sound always goes through the pedal's chip: the bypass relay is switched on at start-up and stays on. Unless a chain
or preset says otherwise, FS1 turns all the effects on and off (`chain.on`; LED1 is lit while they're on) and FS2 taps the
tempo (LED2 flashes to it). A preset always loads with the effects on. These are only default routes
(`kCommonSetup` in `Engine.cpp`, then the chain's `kChainSetup`, where `unroute all` drops the common ones).

Around every chain (**All effects** on the Preset screen): the triggers, envelopes and pitch detector read the guitar as
it comes in, then `chain.input` (-24..24 dB), then the effects mixed with the signal before them (`chain.mix`, 1: the
effects alone), then `chain.output` (-24..24 dB). Both gains start at 0 dB. With `chain.on` off the guitar passes through
as it came, with neither gain.

The chain's routes and parameters live:
`routes` lists them and `route`/`unroute` change them live. Over the UART console: `list` shows the chain's parameters, `set <id> <value>` changes one, and
`cpu` shows the audio load. With everything in `playground` on at 48 dB/oct, the load is about 19 % of the budget.

### Starting a new effect

An effect is a class deriving from `Effect` ([lib/Module.h](software/pedal/lib/Module.h)) in its own folder under
`software/pedal/effects/`: declare its parameters as a `ParamDesc` array, read them in `Update()`, and process audio in
`Process()`. [Tremolo](software/pedal/effects/tremolo/) is a short example to copy. Then add a chain file that uses it,
and try it with the render tool before flashing. Make the change on a short-lived branch from `main`:

```bash
git switch main && git switch -c fx/my-effect
make flash
```

The effect shows up in the web app's list by itself. The comment at the top of its header says what it is and where it goes:

```cpp
// Tremolo: volume modulated by an LFO, free-running or synced to the tap tempo.   <- its tooltip
//
// Name: Tremolo
// Groups: Modulation            <- as many as fit: Drive, Amp & Cab, Dynamics, EQ & Filters, Modulation, Pitch, Delay,
//                                  Reverb, Ambient, Tape & Lo-Fi, Rhythm & Loop, Sources, Mixing
// Source: DaisySP               <- for code from elsewhere, with Upstream: and License:
```

### Porting an effect

The effects from other projects, and how each came in:

| Folder | From | How |
|--------|------|-----|
| `airwindows/` (`Aw...`) | [Airwindows](https://github.com/airwindows/airwindows), 89 plugins | Their own code, unchanged, in `deps/airwindows`, with wrappers written by `tools/port/airwindows.py` |
| `daisysp/` (`Ds...`) | DaisySP and DaisySP-LGPL | Wrappers around `deps/DaisySP` and `deps/daisysp-lgpl` (the reverb and the compressor are LGPL-2.1) |
| `mutable/` (`Mi...`) | Mutable Instruments Clouds and Rings | Wrappers around `deps/mutable` |
| `chowdsp/` (`Cd...`) | chowdsp_wdf, KlonCentaur | Circuits built from `deps/chowdsp_wdf` |
| `cloudseed/` | CloudSeedCore | A wrapper around `deps/cloudseed`: virtual pedal only (64 MB of RAM) |
| `nam/` | Neural Amp Modeler's small models | Wrappers around `deps/nam`; captures go in with `tools/port/nam_captures.py` |
| `daisyseedprojects/` (`Bk...`), `funbox/` (`Fb...`), `teensy/` (`Ty...`), `q/` (`Q...`) | DaisySeedProjects, FunBox, the Teensy audio library, Q | Written anew for this engine: theirs lean on their own boards or libraries |

To bring in another one:

1. **Check its licence.** MIT, BSD and the like are fine: keep the licence file with the code. GPL code would make the
   whole firmware GPL, so none is in here. A DAW plugin can be ported only if its source is published: a `.vst3` or
   `.dll` is compiled for PCs and can't run on the pedal.
2. **Wrap or rewrite?** Wrap code whose processing takes and gives samples and nothing else: put it in
   `software/deps/<name>/` with its licence and a README naming the commit, and `#include` its sources from the
   wrapper's `.cpp`. Rewrite when it's short, or tied to a board or a framework. C works too: a `.c` file under
   `pedal/effects/` is compiled as C, and named in the wrapper's header with `// Also built from: effects/...`.
3. **Make it fit the rules.** Memory is in the object, none is allocated while playing. `Init()` must put it back exactly
   as new: `lib/Renew.h` does that for code that only has a constructor. `Process()` gets at most 64 samples, mono.
4. **Check it**: `cd software/tools/bench && ./build/bench-all --check m12` (after `bench.py`; `--list` shows the numbers)
   plays notes through it at every parameter's ends and looks for silence, runaway levels and leftovers from before `Init()`.
5. **Try it on a pedal**: `python tools/bench/hwtest.py COM5 --only MyEffect` flashes it alone, times it and sees that the
   pedal still answers. With `--audio` and the audio interface wired to the pedal, in and out, it also plays notes
   through and compares what comes back with the PC's version. It erases the pedal's chain: flash yours again after.

An effect that doesn't fit the v3.x pedal is still welcome: it plays in the virtual pedal and in Sample mode, and the page
marks it "virtual only" and says by how much it's over (RAM 146%).

## Where things stand

The state of the work, for whoever picks it up next. Branch `arch/split-main`; see the roadmap in
[ARCHITECTURE.md](ARCHITECTURE.md#roadmap).

- **Done and tested on the PC:**
  - Steps 1–7 and 7b of the roadmap.
  - The web app (Play, Envelope, Pitch, Chain editor, Render, Listen).
  - The pitch detector (`lib/pitch`), in the render tool and the Pitch tab only. It compiles into the firmware but
    nothing calls it yet. On `gen:chords` (chord mode, threshold 0.3) the page names 7 of 8 chords (a stray
    harmonic turns Em into EmMaj7); octave doublings are often reported as one note.
  - Every chain builds at about 84–89 KB of flash; flinch also uses about 470 KB of RAM for its buffers.
  - Renders with no modulation are bit-identical to the effects alone.
- **Not yet checked on the hardware:**
  - The knobs aren't fitted, so their ADC inputs float. Use "Unroute knobs" in Play (under the pedal).
  - Routes with ends (`route knob1 lpf.freq abs 300 3000`, `trigger <lo> <hi>`) and the envelopes' hold curve
    need the latest firmware: a pedal flashed before them answers the page's route commands with an error.
  - The latest firmware (envelopes with retrigger, one-sweep rule, `range` command, saw-up/saw-down labels) hasn't been
    flashed and played. Run `cpu` with it: the detector and two envelopes should add about 1–1.5 % of the
    budget.
  - The guitar's real input level (in dBFS) is unknown, so the envelopes' default trigger levels (-40 dB) may
    need moving. The Envelope tab shows it.
- **How changes were checked:**
  - The render tool, in batch mode and `--live` (scripts drive it over stdin: `run N`, then read 2N floats and a
    status line).
  - Headless Chrome via the DevTools protocol against `serve.py --port 8765`, clicking through the page and
    taking screenshots.
  - A firmware build of every chain (`make CHAIN=<name>` in `software/stm32h7b0vbt6_guitar_pedal`).
- **Gotchas:**
  - Labels in `list` are separated by spaces, so a parameter's labels must not contain spaces (`saw-up`, not
    `saw up`).
  - The registry holds 128 parameters and 16 modules: each chain's own, plus `led`, `lfoA`..`lfoD`, `detect`,
    `env1`, `env2`.
  - The helper rebuilds the render tool for a chain on each run (`render.sh` calls `make`), but a Listen session
    already running keeps its old binary: press Listen again. Restart `serve.py` only when `serve.py` itself
    changes, and reload the page after changing its JavaScript.
  - Presets are plain command text, so a preset using an old parameter name (e.g. `env.level`) fails on that
    line only.
  - Every chain file needs a `CHAIN_ENVELOPE(<name>);` line (after `kChainName`), or the build fails to link
    (`undefined reference to kChainEnvelope`). Chains written before envelope files need `CHAIN_ENVELOPE(default);`
    added, or opening and re-saving them in the chain editor.
- **The user's own files:** `software/pedal/app/chains/mychain.cpp` and `filters2.cpp` are the user's chain
  experiments. They're untracked; don't commit or delete them. They predate envelope files, so they need
  `CHAIN_ENVELOPE(default);` added (see Gotchas).
- **Next on the roadmap:**
  - Step 8: presets in flash (`dump/save/load`, the last loaded preset at power-up).
  - Step 9: render events file + `plot.py`.
  - Step 10: a selftest chain.
