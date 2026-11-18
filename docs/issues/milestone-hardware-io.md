## Goal

Add physical controls (rotary encoders and a crossfader) and proper audio I/O (1/4" line in, 1/4" line out, 1/8" headphones) to the Waveshare ESP32-P4-WIFI6-Touch-LCD-4C synth. Plugging into the 1/4" out or the headphones must disable the onboard speaker.

## Decisions

- **MIDI is BLE only.** No USB MIDI. BLE MIDI runs on the ESP32-C6 through ESP-Hosted, as already planned.
- **Audio is option A: our own I/O board.** A WM8960 codec on I2S1, on a custom board that plugs into the 4C's 40-pin header. Pi audio HATs only offer 3.5 mm jacks, and we want 1/4" in and out. Option B (USB audio) is dropped.
- **The I/O board uses the Raspberry Pi HAT outline:** 65 × 56.5 mm, M2.5 holes 58 × 49 mm apart. The 4C's back matches the Pi HAT pattern exactly. Its header is rotated 180° from a Pi's: Waveshare odd pin `n` = Pi `40 − n`, even pin `n` = Pi `42 − n`. With the board face down, the header is lower right.
- **Encoders: one M5Stack Unit 8Encoder (U153).** 8 push encoders, a toggle switch and RGB LEDs behind one I2C device (0x41), for about $15 with the knobs included. It measures 128 × 24 mm (5.04 × 0.94"), slightly wider than the 126 mm display. It plugs into a Grove connector (J5) powered at 5 V; the unit has its own 5 V→3.3 V converter.
- **Crossfader = master dry/wet.** It scales the delay and reverb sends together on top of each effect's stored mix, with an equal-power curve and dead zones at both ends. Once line in exists, it also sets dry/wet over the incoming audio. It's read over I2C from a Qwiic connector (J6). The part is not chosen yet; candidates are an Adafruit NeoSlider or a slide pot plus an ADS1115.
- **Controls have their own I2C bus:** GPIO2 = SDA, GPIO3 = SCL, 4.7 kΩ pull-ups on the I/O board. Seesaw/STM32 control boards need short waits between write and read, and those shouldn't stall touch polling on the shared bus (GPIO7/8). GPIO4/5 are routed to J7 as spare interrupt lines.
- **Knobs follow the screen.** Each screen gives the 8 knobs their jobs. Push-and-turn is a second layer, a press resets or switches page, and the toggle can work as shift.
- **The speaker is muted in firmware** from the jack-detect signals (NS4150B amp enable on GPIO53, active-high), not only by the jack's mechanical switch.

## Step 0: GPIO survey (done)

- [x] Header GPIOs mapped from the Waveshare schematic and checked against the BSP and `sdkconfig`. Free: GPIO2–5, 20–22, 28–32, 46–52, plus 34–36 (strapping pins). Avoid 24/25 (USB-Serial-JTAG console) and 37/38 (UART0 console).
- [x] Pin order of the 4-pin I2C connector (J6 on the 4C) taken from the schematic: GND, 3V3, SDA, SCL, the same as Qwiic. Still to meter which end is pin 1.
- [x] Shared bus scanned at boot (`scan_i2c_bus()`): 0x18 ES8311, 0x40 ES7210, 0x5D GT911. **0x1A (WM8960) is free.**
- [x] Option A chosen; there are plenty of pins.

Full map: `docs/HARDWARE_PINS.md`.

## Pin allocation

| Use | GPIO |
|---|---|
| I2S1 MCLK / BCLK / LRCK | 47 / 22 / 52 |
| I2S1 DACDAT (P4 → codec) / ADCDAT (codec → P4) | 30 / 46 |
| WM8960 control | shared I2C, GPIO7/8, address 0x1A |
| Controls I2C SDA / SCL | 2 / 3 |
| Spare INT (J7) | 4 / 5 |
| Jack detect: 1/4" out / phones / 1/4" in | 28 / 29 / 31 |

## I/O board (`hardware/io_board`, KiCad 10)

Schematic is done (ERC clean). Its main parts:
- **Codec:** WM8960, with a 3.3 V LDO from 5 V for the analog supply and a 1.8 V LDO for the core (DCVDD must be ≤ AVDD and DBVDD). The speaker outputs are unused.
- **Outputs:** HP_L/R → 100 µF DC blocks (datasheet Fig. 15) → 3.5 mm phones jack, and → 100 Ω → 1/4" TRS line out.
- **Line in:** 1/4" TRS → 2:1 divider (WM8960 full scale is 1 Vrms) → 2.2 µF → LINPUT2/RINPUT2.
- **Jack detect:** the tip-normal contact with a 220 kΩ pull-up. Plugged = HIGH.
- **ESD:** bidirectional TVS on every jack line. 5 V H5VLD3B on the outputs and detect lines, 12 V H12VSD3B on the line-in tip and ring.
- **Connectors:** J5 Grove (8Encoder), J6 Qwiic (fader), J7 spare INT lines.
- **Parts:** reuses the Starion warning light HAT's capacitors and resistors where values match. The WM8960 itself isn't stocked at JLCPCB/LCSC; buy it from DigiKey or Mouser.

Layout: parts are placed and most nets are routed. DRC shows 0 errors.
- [ ] Hand-route the remaining gaps: +3V3 (U1 pin 10 to C4), CTRL_SDA, CTRL_SCL, +5V to J5, and I2S_DACDAT (R4 to U1 pin 14).
- [ ] Stitch the 4 remaining ground-pour islands.
- [ ] Review the audio path (WM8960 → C13/C14 → jacks) and keep the VMID caps tight to the chip.
- [ ] Clean up the silkscreen.
- [ ] Check height: the 100 µF caps (11.5 mm) and 1/4" jacks sit behind the display.
- [ ] Meter-check the 8Encoder's SDA/SCL idle voltage (≤ 3.3 V) before first connection.

## Firmware

- [ ] Second I2C controller on GPIO2/3, plus an 8Encoder driver (register map from `m5stack/M5Unit-8Encoder`).
- [ ] Poll from the same Core 0 task as touch. Changes go through the seqlock `PadState` → `applyUiState()` on Core 1, never directly to ESP32Synth.
- [ ] Knob mapping per screen, with push-and-turn, press and toggle as described above.
- [ ] Crossfader → master dry/wet (equal power, dead zones).
- [ ] WM8960 driver on I2S1 at 48 kHz.
- [ ] Mix line input into the master buffer through `setCustomDSP()` so the pad effects process it.
- [ ] Jack detect → speaker mute: ramp down, pull GPIO53 low, ramp back up on the new path. Show an output icon on screen.
- [ ] Lower latency from `SYNTH_DMA_BUF_COUNT 6 × 512` (about 64 ms) to about 3 × 128 (about 8 ms), then re-run the display stress test.

## Acceptance criteria

- [x] Step 0 survey committed as `docs/HARDWARE_PINS.md`, with the option A/B decision.
- [ ] Encoders step reliably (no missed or doubled detents in fast spins) while touch and audio run.
- [ ] Crossfader sweeps smoothly with no zipper noise and stable endpoints.
- [ ] Plugging into the 1/4" out or the headphones mutes the speaker within about 50 ms, with no pop; unplugging restores it.
- [ ] Line in passes through the pad effects; round-trip latency measured and documented (target ≤ 10 ms).
- [ ] No audio glitches during simultaneous touch + encoders + line in + full display redraw.
- [ ] Parts list with links committed to `docs/HARDWARE_BOM.md`; wiring notes in `docs/HARDWARE_WIRING.md`.

## Later options

- **More controls:** a second 8Encoder (its address can be changed in software), DuPPa I2CEncoder V2.1 boards (about $6 each, RGB-lit knobs that can go anywhere), or a custom controls board with its own MCU handling 45–60 mm faders.

## Depends on

Milestones 1–2 (audio out plus display and touch running together) and the UI milestone (`docs/issues/milestone-ui-design.md`), so the controls have screens to drive. Independent of BLE MIDI.
