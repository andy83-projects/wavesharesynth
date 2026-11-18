# Hardware Pin Survey (Milestone 6, Step 0)

Status: **draft**. Pinout and plan decisions recorded below. The meter checks are still open.

Sources:
- Schematic: `ESP32-P4-WIFI6-Touch-LCD-XC-Schematic.pdf` (files.waveshare.com, Rev 1.1), "Interface" block, connectors J8 / J6 / J4
- Board silkscreen (schematic page 2)
- BSP `managed_components/waveshare__esp32_p4_wifi6_touch_lcd_xc/include/bsp/esp32_p4_wifi6_touch_lcd_xc.h`
- `sdkconfig`

## 40-pin header (J8)

With the board face down, the header is in the **lower-right corner**. The I/O board's mating header (`hardware/io_board`, J1) is placed to match.

The header is a 2.54 mm **female socket**. Waveshare's wiki says a pin-header adapter is needed for HATs.

**Waveshare numbers it in reverse from a Raspberry Pi**: The board is rotated 180° relative to a Pi: Waveshare odd pin `n` = Pi pin `40 − n`, and even pin `n` = Pi pin `42 − n`. Waveshare odd pins are the inner row, as on a Pi. Under Pi numbering, the power, ground, I2C and UART positions all match a Pi, so Pi HATs line up electrically. Fit inside the round enclosure is a separate question.

| Pi pin | WS pin | Signal | | Signal | WS pin | Pi pin |
|---|---|---|---|---|---|---|
| 1 | 39 | 3V3 | | 5V | 40 | 2 |
| 3 | 37 | **SDA (GPIO7, shared bus)** | | 5V | 38 | 4 |
| 5 | 35 | **SCL (GPIO8, shared bus)** | | GND | 36 | 6 |
| 7 | 33 | GPIO29 | | TXD (GPIO38, UART0 console) | 34 | 8 |
| 9 | 31 | GND | | RXD (GPIO37, UART0 console) | 32 | 10 |
| 11 | 29 | GPIO21 | | GPIO22 | 30 | 12 |
| 13 | 27 | GPIO20 | | GND | 28 | 14 |
| 15 | 25 | GPIO28 | | GPIO5 | 26 | 16 |
| 17 | 23 | 3V3 | | GPIO4 | 24 | 18 |
| 19 | 21 | GPIO3 | | GND | 22 | 20 |
| 21 | 19 | GPIO2 | | GPIO35 | 20 | 22 |
| 23 | 17 | GPIO50 | | GPIO36 | 18 | 24 |
| 25 | 15 | GND | | GPIO49 | 16 | 26 |
| 27 | 13 | GPIO24 (USB1P1_N) | | GPIO25 (USB1P1_P) | 14 | 28 |
| 29 | 11 | GPIO51 | | GND | 12 | 30 |
| 31 | 9 | GPIO32 | | GPIO34 | 10 | 32 |
| 33 | 7 | GPIO48 | | GND | 8 | 34 |
| 35 | 5 | GPIO52 | | GPIO31 | 6 | 36 |
| 37 | 3 | GPIO47 | | GPIO46 | 4 | 38 |
| 39 | 1 | GND | | GPIO30 | 2 | 40 |

The 5V pins connect straight to `VCC_5V` (USB input, D3 TVS clamp). The schematic gives no current rating for 5V or 3V3.

### Usable GPIOs on the header

The ESP32-P4 GPIO matrix can route I2S, UART, SPI, PCNT and LEDC to any of these pins. Only ADC is tied to specific pins.

| GPIO | Notes |
|---|---|
| 2, 3, 4, 5 | Free (JTAG pins by default; fine for general use) |
| 20, 21, 22 | Free, **ADC1-capable** (P4 ADC1 = GPIO16–23) |
| 28, 29, 30, 31, 32 | Free |
| 46, 47, 48 | Free |
| 49, 50, 51, 52 | Free, **ADC2-capable** (P4 ADC2 = GPIO49–54). Wi-Fi runs on the C6, so ADC2 has no Wi-Fi conflict |
| 34, 35, 36 | **Strapping pins.** Use as outputs only, or as inputs that can't be held low at reset |

That is **22 GPIOs**, 19 of them unrestricted.

### Don't use

| GPIO | Why |
|---|---|
| 7 / 8 | Main I2C bus (codec, touch, mic ADC). Use it as I2C only |
| 24 / 25 | USB full-speed PHY = USB-Serial-JTAG (`CONFIG_ESP_CONSOLE_SECONDARY_USB_SERIAL_JTAG=y`). This is the `/dev/cu.usbmodem*` flash/console port |
| 37 / 38 | UART0 = primary console (`CONFIG_ESP_CONSOLE_UART_NUM=0`) and the USB-to-UART bridge. Strapping pins too |

## GPIOs the board already uses (not on the header)

| Function | GPIO |
|---|---|
| I2C SDA / SCL | 7 / 8 |
| ES8311 I2S DOUT, LRCK, DSIN, SCLK, MCLK | 9, 10, 11, 12, 13 |
| C6 SDIO (ESP-Hosted) | 14–19 (Waveshare default; not on the header either way) |
| LCD backlight / LCD+touch reset | 26 / 27 |
| SD card D0–D3, CLK, CMD | 39–42, 43, 44 |
| Speaker amp enable (NS4150B, active-high) | 53 |

## 4-pin I2C connector (J6, SH1.0, silkscreen "I2C")

From the schematic: **1 = GND, 2 = 3V3, 3 = SDA, 4 = SCL**. This is the same order as Qwiic/STEMMA QT, on the same `ESP_I2C` bus as the header's SDA/SCL.

- [ ] **Still to do:** check with a meter which physical end of the connector is pin 1 before plugging in a Qwiic cable.

The second SH1.0 connector (J4, "C6_UART": TXD, RXD, GND, IO9) belongs to the C6 and is not usable for controls.

## Devices already on the shared I2C bus

Boot-time scan (`scan_i2c_bus()` in `main/main.cpp`, 2026-11-18, run after codec and touch init) found exactly three devices:

| Device | Address | Status |
|---|---|---|
| ES8311 codec | 0x18 | Confirmed by scan |
| ES7210 mic ADC | 0x40 | Confirmed by scan |
| GT911 touch (ID "927", config v130) | 0x5D | Confirmed by scan |

**WM8960 at 0x1A is free.** No other addresses respond.

Candidate parts: WM8960 = 0x1A, ADS1115 = 0x48–0x4B, seesaw encoder = 0x36+, PCF8574 = 0x20–0x27. None of these collide with the scanned addresses. The encoder and fader boards go on the separate controls bus anyway.

## Decisions (2026-11-18)

1. **Our own I/O board** plugs into the 40-pin header. It carries a WM8960 codec on I2S1, a 1/4" TRS line in, a 1/4" TRS line out and a 3.5 mm headphone jack, each with jack detect. Option A is chosen; off-the-shelf Pi audio HATs only have 3.5 mm jacks.
2. **8 push encoders over I2C: one M5Stack Unit 8Encoder (U153).** It's one I2C device at 0x41, 128 × 24 mm, and takes 5 V on Grove connector J5. Each knob's job changes with the screen. Push-and-turn gives a second layer, a press gives reset or page switch, and the toggle switch can act as shift.
3. **A digital crossfader over I2C** sets master dry/wet. It scales the delay and reverb sends together on top of each effect's stored mix, with an equal-power curve and dead zones at both ends. Once line in exists, it does dry/wet over the incoming audio too.
4. **Controls get their own I2C bus**, a second controller on header GPIOs. Seesaw-style boards need short waits between write and read, and that shouldn't hold up touch polling on GPIO7/8. The WM8960's control port stays on the main bus (0x1A, written only at setup and on jack changes).

### Pin allocation

| Use | GPIO | Header pin (Pi numbering) |
|---|---|---|
| I2S1 BCK | 22 | 12 |
| I2S1 WS | 52 | 35 |
| I2S1 DIN (codec → P4) | 46 | 38 |
| I2S1 DOUT (P4 → codec) | 30 | 40 |
| I2S1 MCLK (unless the board has its own crystal) | 47 | 37 |
| Controls I2C SDA | 2 | 21 |
| Controls I2C SCL | 3 | 19 |
| Spare INT 1 (J7) | 4 | 18 |
| Spare INT 2 / fader INT (J7) | 5 | 16 |
| Jack detect: 1/4" out | 28 | 15 |
| Jack detect: headphones | 29 | 7 |
| Jack detect: 1/4" in | 31 | 36 |
| Spare | 20, 21, 32, 48–51 (+ 34–36 strapping) | |

The controls bus has pull-ups on the I/O board, at 3V3.

### Candidate parts (to confirm)

| Part | Why |
|---|---|
| M5Stack Unit 8Encoder (U153), chosen | 8 push encoders, toggle, RGB LEDs as one I2C device (0x41), about $15. Grove, 5 V. |
| Adafruit NeoSlider (seesaw slide pot) or a slide pot + ADS1115 | Fader read over I2C. Check travel length and feel before choosing |
| WM8960 | Codec: line in/out, headphone amp, I2C 0x1A |

## Open questions

- How much current the 5V and 3V3 rails can supply (not in the schematic). Check the regulator part number.
- Physical layout: a board directly on the header, or a ribbon cable to a control surface beside the round display.
- What fader to use: the travel length we want, and whether a contactless (hall/optical) fader is worth it for durability.
