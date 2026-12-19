# Hardware Changelog

Each board revision has its own KiCad project folder, so two revisions can be opened side by side:

| Folder | Revision |
|--------|----------|
| `STM32H7B0_GuitarPedal_v3.0/` | Upstream original ([GuitarML/GuitarPedalSTM32](https://github.com/GuitarML/GuitarPedalSTM32)) |
| `STM32H7B0_GuitarPedal_v3.1/` | This fork's current board |

How revisions are managed:
- A folder is frozen once its boards are ordered, and the commit is tagged `hw-vX.Y`. That tag records the exact fab files that were sent.
- The next revision starts as a copy of the latest folder, on a `hw/vX.Y` branch. It is merged into `main` and tagged when it is ordered.
- Planned changes are listed here before they are drawn, and move to the revision's change list once they are in the schematic.

## v4.0 (planned): GD32H7, with isolated USB

The next board changes the MCU to a GD32H7 (600 MHz, more flash). The v3.2 list below still applies where it isn't about
STM32H7B0 pins: its GPIO, timer, PA8/PA9/PA11 and BOOT0 notes have to be worked out again for the new chip.

### USB port for flashing, instead of the ST-LINK

A USB-C port to flash the pedal and connect it to the web app, so no ST-LINK is needed. **It must be galvanically isolated.**

**Why.** On v3.1, with silence in, the pedal's output has tones at exactly 8 and 16 kHz, about -90 dBFS at the interface's
input (2026-12-16). They're there with every effect off. The pedal was connected to the same computer twice: through the
ST-LINK's ground, and through the audio interface. High-speed USB has a frame every 125 us (8 kHz), so the likely cause is USB
current in that ground loop. Not proven yet: see "Check first". A USB port without isolation builds the same loop into every
pedal. A full-speed port (12 Mbit/s) wouldn't avoid it: its frames come at 1 kHz, where it's easier to hear.

**Recommended: USB-to-serial bridge and a digital isolator.**

```
   computer side (GND_USB)                  |  gap  |             pedal side (GND)
USB-C ─ ESD ─ USB-serial bridge (CP2102N) ──[ ISO7741 ]── PB10/PB11 (serial), NRST, BOOT ─ GD32H7
         5 V from the computer              |       |     3.3 V from the pedal's 9 V
```

- **Same serial link as today.** The GD32H7's bootloader listens on PB10/PB11 (its USART2; also PA9/PA10 and PA2/PA3), the pins
  the console uses on v3.1. The web app already flashes over this link from the browser (`tools/web/js/stm32boot.js`), so
  the firmware needs no USB code.
- **Four channels, three in and one out** (ISO7741 or similar): data in, data out, and the bridge's DTR and RTS for BOOT and
  reset, so a blank or broken pedal can be flashed with no buttons.
- **Unplugged, it must run normally.** With no USB power the isolator's outputs go to their default level. Choose the part and
  the stage after it so that then serial in is high, reset is released and BOOT is low. Opening the port can move DTR and
  RTS together: that mustn't reset the pedal (the usual two-transistor circuit handles it).

**Alternative: the GD32H7's own USB through a USB isolator.** Only worth it for MIDI or audio over USB. The bootloader's USB (DFU)
is on USBHS0, so use an isolator that does high speed (ISOUSB211); ISOUSB111 is only low and full speed. It needs USB code in
the firmware, a 480 Mbit/s layout, and the USB PHY's supply wired as GigaDevice's AN126 and AN117 say, or DFU isn't recognised.

**Rules for either one:**

- **No shared power.** The computer's 5 V feeds only its side of the isolator, and the pedal always runs from 9 V. Don't carry power
  across with an isolated DC/DC: its switching would be a new noise source.
- **Nothing crosses the gap but the isolator:** no copper on any layer under it, no ground pour, no ferrite or 0 ohm link between
  the grounds. Decouple both sides right at the part.
- **The USB shell doesn't touch the enclosure.** The enclosure is audio ground through the jacks, so a metal shell touching it undoes
  the isolation. Connect the shell to GND_USB, and leave clearance or use a plastic insert in the cutout.
- **USB-C basics:** 5.1 kohm from each CC pin to GND_USB, and an ESD array at the connector, on the computer's side.
- **Optional footprint, not fitted:** about 1 nF (safety rated) with 1 Mohm across the gap, in case radio noise or static needs a path.
- **Keep it away from the audio:** port, bridge and isolator at the digital edge, far from the input buffer and codec.
- **Keep small SWD pads for debugging.** A debugger there joins the grounds again, so unplug it for noise measurements, or put a
  USB isolator that supports high speed on its cable.

**Check first, on v3.1** (no new hardware needed). Record silence with the effects off:
1. ST-LINK connected: the 8 and 16 kHz tones are there.
2. ST-LINK unplugged from the pedal, pedal on its 9 V supply: if they go, the loop is confirmed. If they stay, the noise has another
   way in (the 9 V supply, or the interface itself) and isolation alone won't fix it.

**Pass mark for v4.0:** the same recording with USB connected and busy looks the same as with it unplugged, with no tone at 1, 8 or
16 kHz above the noise.

**Confirm before drawing:** the bootloader pins and BOOT levels for the exact GD32H7 part and package (AN126 and its user manual), and
the isolators' supply ranges.

### Firmware and web app impact

- **Flashing:** `stm32boot.js` follows ST's protocol and refuses any chip that isn't an STM32H7A3/B3/B0. It needs the GD32H7's chip ID,
  flash sectors and any protocol differences. Run locally, the page flashes through the ST-LINK: it has to use serial instead.
- **Finding the pedal:** the page looks for ST's USB vendor ID (0x0483). It needs the new bridge's.
- **Entering the bootloader:** `platform/Bootloader.cpp` jumps to the STM32's bootloader address, which will differ.

### Audio path: inputs, outputs, mono/stereo, dry/wet, mute and bypass

Two inputs and two outputs, analog dry plus digital wet on each side, and one set of rules for mute and bypass. The pedal still works
as a plain mono pedal. v3.2 builds the left half of this (one channel, see v3.2 below), so it can be proven on a mono board first.

**Why stereo.** Wide modulation, ping-pong delays and stereo reverb need two outputs. Two inputs allow a stereo source (a keyboard, the
end of a stereo board) or two mono instruments, for example guitar on L and bass or vocals on R. Each can have its own effects, or one
can drive the other's (its envelope sweeping a filter on the other: sidechain).

**Why analog dry.** At the moment the guitar only reaches the codec while the bypass relay is on, so an effect can't hear what was
played before it is engaged, and switching the relay costs a few ms plus a click mute. (`fx/flinch` works around this by keeping the
relay on and passing dry through the codec, which adds about 1 ms and an A/D/A conversion.) With an always-on buffer the codec always
hears the instrument, and the dry signal has no latency or conversion.

**Most of the digital path is stereo already.** The CS4270 is a stereo codec, and the SAI DMA already carries both channels. The
firmware reads only the left input and sends silence to the right output (`platform/AudioIO.cpp`). The reverb already computes L and
R and averages them to mono.

#### Signal path (one channel; L and R are the same)

```
                  ┌── dry (analog) ──────── [dry mute] ──┐
IN ─[K1]─ buffer ─┤                                      ├─ summing op-amp ─[K1]─ OUT
                  └── codec ADC ─ MCU ─ codec DAC ─ wet ─┘
   K1 de-energised (pedal off): IN wired straight to OUT
```

- **Input buffer, always on:** about 1 MΩ (op-amp or JFET), so either input takes a guitar or bass. An instrument/line switch per
  input would suit keyboards and synths too. It feeds the codec ADC and the analog dry path.
- **Dry mute:** an analog switch IC per channel, driven by an MCU GPIO, not a relay: it switches in microseconds with no contact
  bounce. Candidates: TS5A3159, DG419, MAX4544. Soften the edge with an RC on the control line or a series resistor. A JFET mute with
  an RC ramp, or a VCA or digital pot for a real dry/wet crossfade, are the alternatives.
- **Summing op-amp:** an inverting mixer adds dry and the DAC's wet.
- **Wet mute:** none in hardware. The firmware writes zeros to the DAC.
- **Bypass relay:** only a power-off fail-safe (see the table below). It switches both the input and the output of each channel, so
  an unpowered buffer never loads the instrument: 2 poles per channel, 4 in all. K1 (HFD4/5-SR) is 2-pole and serves one channel
  today, so fit two of them or one 4-pole relay. **It must drop back to bypass when power goes**: a non-latching relay does this by
  itself; a latching one needs a reserve capacitor to pulse it back. Check which kind HFD4/5-SR is before keeping it.

#### Jacks

- **Switched jacks with a GPIO on each switch,** so the pedal knows what is plugged in. Only IN R and OUT R need detecting: IN L and
  OUT L are always assumed.
- **IN R is normalled to the L buffer's output.** With no plug in IN R, its switch feeds the R buffer from L, so both ADC channels and
  both dry paths carry the guitar. Mono in, stereo out then works without any digital copying, and the dry is still analog on both
  sides.
- **OUT L is also the mono output.** With no plug in OUT R, the firmware puts the whole mix on L.

#### Modes, chosen from the jacks

| IN R | OUT R | Mode | Dry | Wet |
|---|---|---|---|---|
| empty | empty | Mono in, mono out (as today) | L analog; R muted | Chain's L (or mono sum) on DAC L |
| empty | plugged | Mono in, stereo out (the usual: mono drive and filters, then stereo modulation, delay and reverb) | Both sides analog (R via the normal) | Chain's L and R |
| plugged | plugged | Stereo in and out, or dual mono (two separate paths): the chain decides | Each side analog | Chain's L and R |
| plugged | empty | Stereo in, mono out, or two instruments into one amp | Both analog dry muted; dry R can't reach OUT L, so dry goes through the codec (about 1 ms) | Dry and wet of both sides summed on DAC L |

- **Mono-safe sum.** Wide stereo chorus can thin out or cancel when L and R are added, so wherever the output is summed to mono the
  chain needs a mono-safe setting (narrower width, or L only).
- A chain can override what the jacks imply (for example: keep R as a separate path even with OUT R empty, if R is a sidechain only).

#### Mute and bypass states (per channel)

| State | Relay | Dry mute | Wet (firmware) |
|---|---|---|---|
| Effect on | energised | open or muted, per the mode above, and per the chain (a 100% wet effect mutes dry) | chain output |
| Bypass (footswitch off) | energised | open | zeros, or trails: delay and reverb tails ring out with their input cut |
| Kill / tuner mute | energised | muted | zeros (the tuner still reads the input) |
| Starting up, or firmware fault | de-energised | n/a | n/a |
| Power off | de-energised | n/a | n/a |

Bypass is buffered, not true bypass: the relay stays energised while powered, so the codec keeps hearing the instrument and effects
re-engage without a gap. At startup the firmware sets the dry mutes and starts the codec before energising the relays, so the change
from hard-wired to buffered is a single step. A watchdog reset drops the relays back to hard-wired.

#### Layout and parts

- **Keep the two channels apart:** matched paths, and the same care with noise for both. Crosstalk between two instruments in dual
  mono is audible.
- **Codec:** keep a stereo codec at least as good as the CS4270.

#### Open questions

- Which switch IC (or JFET, VCA, digital pot) to use for the dry mutes.
- Wet lags dry by about 1 ms, so any time both are audible (crossfades, dry/wet mix effects) there is slight comb filtering.
- Stereo in, mono out takes its dry through the codec. The alternative is a third analog switch that adds dry R into the L sum, which
  keeps it analog at the cost of one more switch and GPIO.
- Whether HFD4/5-SR is latching (see the bypass relay above).

#### CPU and memory

Effects don't need stereo versions. A mono effect runs once on one path, or as two copies for both paths (twice its CPU and RAM).
Only naturally stereo effects (chorus, delay, reverb, auto-pan) get stereo versions with 2 inputs and 2 outputs, which cost little
more than mono. A mono front end and a stereo back end is cheap; everything doubled is not.

Delay memory doubles in stereo. Today one copy of Tape Delay, Multi-Tap or Granular Delay reserves 512 KB (2.7 s of floats), and the
Looper 750 KB (8 s at 16 bits). One stereo long delay is 1 MB and a stereo looper 1.5 MB, which is more than the GD32H7's internal
SRAM (about 1 MB; check the exact part). See Memory below.

#### Firmware and web app impact

- **Audio I/O and engine:** pass L and R through. The module interface (`Process(float *buf)`) stays the same.
- **Jacks, mutes and relays:** read the IN R and OUT R detect GPIOs, pick the mode, drive two dry mutes and the relays, and follow the
  startup order above. Debounce jack changes and mute briefly while switching modes.
- **Chain editor and generator:** L and R ports on the input and output nodes, a stereo effect node with 2 inputs and 2 outputs, and
  linked copies (two copies sharing one set of settings, for a stereo filter or compressor). This is the largest piece. Existing
  mono chains stay valid: the input feeds the path, and the output is copied to both sides.
- **Envelopes and pitch detection:** a setting for which input they hear (L, R or both). Pitch detection on both inputs costs
  twice the detector (about 15 KB flash, plus its CPU).
- **PC tools:** the render tool reads and writes stereo WAV (it mixes down to mono today); the virtual pedal takes a second input
  channel (it can already output 1 or 2 channels).
- **Web app:** stereo playback and Before/After, a mode indicator (which jacks are in), and the CPU and flash figures count each copy.
- **Presets and routes:** no change; parameters stay named per module.

### Memory: external PSRAM and flash (both fitted, exact parts TBD)

The GD32H7 has far more internal flash than today's 128 KB, so code fits on the chip, stereo included: each effect is a few KB. RAM
runs out first, and stereo makes it worse. Saved content (several chains, presets, samples, loops) needs somewhere to live that
survives power-off. One chip can't do both well: PSRAM forgets everything at power-off, and flash is slow to write and wears out.
Both are cheap, so fit both.

**PSRAM: 8 MB, quad SPI, SOP-8, 3.3 V,** on its own OctoSPI port.
- Candidates, all with the same pinout (1 CE#, 2 SIO1, 3 SIO2, 4 VSS, 5 SIO0, 6 SCLK, 7 SIO3, 8 VDD): APS6404L-3SQR (AP Memory),
  LY68L6400SLIT (Lyontek), ESP-PSRAM64H (Espressif), IPS6404LSQ (IPUS), VTI7064MSME (Vilsion; check it has quad mode).
- Holds the long buffers: delays, the looper, granular delay, freezes. These read only a few samples per output sample, so the
  external RAM's latency is fine. Keep short buffers that are read many times per sample in internal RAM: chorus, flanger, reverb,
  and the pitch detector's working memory.
- 8 MB holds about 43 s of stereo 16-bit audio at 48 kHz: long stereo loops, and several long delays at once.
- Move one block per audio block by DMA (CS# low for at most about 8 µs, which PSRAM refresh requires).

**Flash: 16 MB quad SPI NOR, SOIC-8 (208 mil) or WSON-8,** on the other OctoSPI port.
- Candidates: W25Q128JV (Winbond), GD25Q128 (GigaDevice). Both come in larger sizes on the same footprint.
- **Saving several chains.** Chains are compiled code, so this needs a firmware decision: either compile several chains into one
  image in the GD32H7's internal flash and choose between them at runtime (simplest), or keep chain images in the external flash and
  copy the chosen one into internal flash or RAM to run. The external flash is useful either way.
- **Also holds:** presets for each chain, samples, impulse responses for cabinets, wavetables, saved loops, and a firmware update
  staged before it is applied.

**Wiring (both chips):** traces under about 3 cm, on the digital side of the board away from the codec; 22 to 33 Ω in series with
the clock; 10 kΩ pull-up on CS#; 100 nF plus 1 µF decoupling at each chip.

**Confirm before drawing:** the GD32H7 part's internal SRAM and flash sizes; that it has two OctoSPI ports and which pins are free
alongside the codec's SAI and the serial port; whether its OctoSPI can map PSRAM into memory for writes as well as reads (or whether
buffers need copying in blocks); and whether it can limit how long CS# stays low.

## v3.2 (planned)

### Analog dry + digital wet, summed at the output

Build the left (mono) half of v4.0's audio path: always-on input buffer, analog dry path with a dry mute, summing op-amp, and K1 kept
only as the power-off fail-safe. The design, mute and bypass states, and open questions are under v4.0's "Audio path" above, so
there is one description for both boards. v3.2 has no IN R or OUT R, so it always runs in "mono in, mono out".

### Other candidates

- **BOOT0:** add a 10 kΩ pull-down from BOOT0 (pin 94) to GND. It floats on v3.0/v3.1, and new boards need the boot-address option-byte fix
  in [DEVELOPMENT.md](../DEVELOPMENT.md) instead.
- **Power jack:** move the power plug to a better position.
- **4-layer board:** move to 4 layers and redo the layout.
- **3V3 regulator (U7) heat:** U7 runs at about 60 °C dropping 9 V to 3.3 V. Solve this.
- **Cost down:** reduce the BOM and fab cost.
- **Remove the RGB LED option (D3, R25), so `LED_R` becomes `FOOT_SWITCH_2`:** on v3.0/v3.1, PA8 is shared between FS2 and the red leg
  of D3, and LED1/LED2 connect after R15/R26, on the same nodes as D3's blue and green legs (`LED_B_ALT`, `LED_G_ALT`). Only one build
  can be fitted: two footswitches + LED1/LED2, or one footswitch + D3. Fitting both shorts PA8 to GND when FS2 is pressed while the red
  LED is driven, and puts LED1 in parallel with D3's blue LED. This fork always builds two footswitches, so drop D3 and R25, rename the
  net to `FOOT_SWITCH_2` (PA8 input only), and give LED1/LED2 their own nets and resistors.
- **Revise the LED layout:** with D3 gone, the LED pins no longer have to fit the RGB option, and 49 of the MCU's GPIOs are unconnected
  on v3.1, so choose the LED count, positions and pins afresh. Points to decide:
  - **How many LEDs, and where:** one per footswitch, a tempo LED, or a small row to show presets or parameters.
  - **PWM on every LED pin,** so LEDs can fade and show brightness (LEDs are destinations in the mod matrix, see
    [ARCHITECTURE.md](../ARCHITECTURE.md)). Today PA9/PA11 are on TIM1 (CH2/CH4), and PA10 (TIM1_CH3) is free. PD12-PD15 (TIM4 CH1-4) are
    also free. Avoid TIM3, which triggers the ADC, and confirm the alternate functions in CubeMX before routing.
  - **Pins to avoid for LEDs:** PC13-PC15 (backup domain, low drive strength) and PC2_C/PC3_C (analog switch pins).
  - **Resistor values:** about 1 mA at 3.3 V through 1.5 kΩ is dim; size each resistor for its LED colour.
  - Free GPIOs on v3.1: PA0-PA2, PA4, PA10, PA12, PB2, PB4, PB8, PB9, PB12-PB15, PC0-PC3, PC6-PC10, PC12-PC15, PD1, PD3-PD15,
    PE0, PE1, PE7, PE8, PE10, PE12, PE14, PE15.

### Firmware impact

- **New GPIO** for the dry mute.
- **Relay** is simply energised at startup.
- **FS2:** the CubeMX pin label for PA8 changes from `GPIO_input_Footswitch2_or_ledR` to a footswitch name (`platform/Footswitch.cpp`).
- **LEDs:** the new pins and PWM timer channels go in `platform/Leds.cpp`, and LED brightness becomes a 0..1 value instead of on/off.
- **Board selection:** firmware will need to know which board it targets, for example `make BOARD=v3.2`.

## v3.1

Changes from v3.0:

- **Programming header (JP1):** 10-pin 1.27 mm (20021121-00010C4LF) changed to the ST-LINK V3 14-pin 1.27 mm (PZ1.27-2x7PTP-L7.2,
  LCSC C55099228). The extra pins carry the ST-LINK virtual COM port, wired to USART3 on PB10 (TX) and PB11 (RX) through the new
  `DEBUG_TX` / `DEBUG_RX` nets.
- **Layout and routing:** changes across the board.
- **Lower-cost parts:**
  - **U8:** CPC1018N → AQY212SX (C719754).
  - **R22:** 1K → 330R (C17630), to give the AQY212SX's LED enough current to switch on and off reliably.
  - **K1:** G6K-2G-Y DC5 → HFD4/5-SR (C64399).
  - **Same-value LCSC substitutions:** C6/C11 1u → C5199872; 2M resistors → C2984387; FB1/FB2 → C21519.
- **BOM:** now also lists the off-board parts: pots, toggles, footswitches, LEDs, knobs, LED bezels and pot dust covers.
- **Fab files:** `fab/GuitarPedalSTM32_v3.1.zip`, `fab/GuitarPedalSTM32_v3.1_BOM.csv` and `STM32H7_GuitarPedal-all.pos`.

## v3.0

The upstream GuitarML design, unchanged. It uses a 10-pin programming header with no UART, and JLCPCB fab files are in `fab/JLCPCB/`.
