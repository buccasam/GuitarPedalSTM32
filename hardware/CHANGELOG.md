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

## v3.2 (planned)

### Analog dry + digital wet, summed at the output

At the moment the guitar only reaches the codec while the bypass relay is on. An effect therefore can't hear what was played
before it is engaged, and switching the relay costs a few ms plus a click mute. The `fx/flinch` firmware works around
this by keeping the relay on and passing the dry signal through the codec, which adds roughly 1 ms of latency and an A/D/A conversion.

```
            ┌──────────── dry (analog) ── [mute switch] ──┐
in ─ buffer ┤                                             ├─ summing op-amp ─ out
            └─ codec ADC ─ MCU ─ codec DAC ── wet ────────┘
```

- **Always-on input buffer:** high impedance (about 1 MΩ, op-amp or JFET). It feeds both the codec and an analog dry path,
  so the codec always hears the guitar and the dry signal has no latency or conversion.
- **Output summing op-amp:** an inverting mixer adds dry and the DAC's wet signal.
- **Dry mute:** an analog switch IC driven by an MCU GPIO, not the relay. It switches in microseconds and has no contact bounce.
  Candidates: TS5A3159, DG419, MAX4544. Soften the edge with an RC on the control line or a series resistor. A JFET mute with
  an RC ramp, or a VCA or digital pot for a real dry/wet crossfade, are the alternatives.
- **Bypass relay (K1):** kept only as a power-off fail-safe that hard-wires in to out when the pedal is unpowered.

Open questions:
- Which switch IC (or JFET, VCA, digital pot) to use for the dry mute.
- Wet lags dry by about 1 ms, so any time both are audible (crossfades, dry/wet mix effects) there is slight comb filtering.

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
