# Development Notes

Notes for building, flashing and writing effects for this fork from Linux or Windows, without STM32CubeIDE.
See [README.md](README.md) for the hardware build and the original project docs.

## Setup

```bash
git clone --recurse-submodules https://github.com/buccasam/GuitarPedalSTM32.git
# or, in an existing clone:
git submodule update --init      # pulls DaisySP into software/deps/DaisySP
```

Tools:
- [Arm GNU Toolchain](https://developer.arm.com/downloads/-/arm-gnu-toolchain-downloads) (tested with 13.2). Set `TOOLCHAIN=` on the make command line if it isn't at `/opt/arm-gnu-toolchain-13.2.Rel1-x86_64-arm-none-eabi/bin/arm-none-eabi-`.
- OpenOCD 0.11+, ST-LINK V3 on the 10-pin JTAG header. The pedal must also be powered from 9 V.

### Windows

```powershell
winget install ezwinports.make xpack-dev-tools.openocd-xpack   # both are added to the user PATH
```
- Arm GNU Toolchain 13.2: unzip `arm-gnu-toolchain-13.2.rel1-mingw-w64-i686-arm-none-eabi.zip` to
  `%USERPROFILE%\tools\` and add its `bin` folder to the user PATH. The `.vscode` configs expect it there.
- [Git for Windows](https://git-scm.com/download/win) at the default location. On Windows the Makefile runs its recipes with
  Git's `sh.exe`, so `make` works from PowerShell, cmd or Git Bash. Set `GIT_USR_BIN=` if Git is installed elsewhere.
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
- One branch per effect, named `fx/<name>` and branched from `main`. This matches upstream, where each effect lives on its own branch.
- To try an upstream effect: `git fetch upstream && git switch -c try-<name> upstream/<branch>`.
- Fixes to shared code (codec, controls, bypass) go on `main` first. Then rebase or merge them into each `fx/` branch.

## Writing an effect

Everything lives in [`Core/Src/main.cpp`](software/stm32h7b0vbt6_guitar_pedal/Core/Src/main.cpp).
Only edit inside the `USER CODE BEGIN/END` blocks if you plan to regenerate code from the `.ioc`.
CubeMX overwrites everything outside them; see the README for the `main.c`/`main.cpp` rename trick.

### Where things go

| What | Where in `main.cpp` |
|------|---------------------|
| DSP objects (DaisySP classes, delay lines, your structs) | Globals in `USER CODE BEGIN PV` |
| One-time `Init()` / default parameters | `main()`, after `MX_*_Init()` and before the SAI DMA starts |
| Per-sample processing | `Process_HalfBuffer()`, between `BEGIN DSP` and `END DSP`. Read `leftIn` and write `leftOut` (mono, floats in -1..1) |
| Knob → parameter mapping | `switch (controlSettingNum)` in the main loop |
| Toggle switches → modes | "Toggle Switches" block in the main loop |
| Aux footswitch action | "Aux Footswitch" block in the main loop |

Keep the bypass footswitch, relay and mute logic as they are unless you are changing bypass behaviour.

### Controls

| Control | Source | Notes |
|---------|--------|-------|
| Knob 1-6 | `controlSetting[0..5]` | 0.0-1.0. Only acted on when it changes by more than 0.5 % |
| Expression | `controlSetting[6]` | Takes over from knob 5 when moved |
| Left toggle | `leftTogglePosition` | 0 = up, 1 = middle, 2 = down (PE9 / PA3) |
| Right toggle | `rightTogglePosition` | 0 = up, 1 = middle, 2 = down (PE13 / PE11) |
| Bypass footswitch | PC11 → `bypass` | Drives relay PD0, mute PD2 and LED PA11 |
| Aux footswitch | PA8 → `aux` | Active while held. LED PA9 |

### Real-time budget

- 48 kHz. Each callback processes 12 samples, so it must finish in **250 µs**, or about **5,800 CPU cycles per sample** at 280 MHz.
  Going over gives clicks and dropouts.
- `Process_HalfBuffer()` runs in the SAI DMA interrupt. Don't block, print, or call HAL I2C/UART functions in it.
- Use `float` with `f` suffixes (`0.5f`, `sinf`). A bare constant like `0.5` is a `double`, which drags the whole expression into
  double precision. The FPU handles doubles in hardware, but they are slower and `sin()`/`pow()` on doubles are much slower than `sinf()`/`powf()`.
- Do expensive parameter maths, such as filter coefficients and `powf`, in the main loop when a knob changes, not per sample.
- To measure load, read `DWT->CYCCNT` at the start and end of `Process_HalfBuffer()` and print the max from the main loop over UART.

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

### Starting a new effect

```bash
git switch main && git switch -c fx/my-effect
# edit Core/Src/main.cpp: replace the delay/reverb objects, the DSP block, the knob switch and the toggle handling
make flash
```

The DaisySP modules in `software/deps/DaisySP/Source` (filters, overdrive, chorus, phaser, etc.) are a good starting point.
Each has `Init(sample_rate)` plus `Process(in)`.
