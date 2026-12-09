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

### Firmware impact

- **New GPIO** for the dry mute.
- **Relay** is simply energised at startup.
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
