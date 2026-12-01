# Waveshare ESP32-C5-Touch-LCD-3.5 — build it yourself

The 3.5" sibling of the [Waveshare 2.8"](WAVESHARE-C5-28.md): the same C5
module and the same CH32V003 helper chip, with a 480x320 panel and different
pins. It builds as the 2.8" (`NM_CYD_C5` plus `WAVESHARE_C5`) plus
`WS_C5_35` for what differs. From upstream SquachWatch v1.51.0 (PR #83 by
slickrick773), where it was brought up on the board. **Never run on a board
here**, so it is not on the web flasher.

| | Waveshare 2.8" | Waveshare 3.5" |
|---|---|---|
| Module | ESP32-C5-WROOM-1, 32 MB flash, 8 MB PSRAM | the same |
| Panel | ST7789 240×320, SPI | **ST7796 320×480**, SPI |
| Panel pins | SCLK 6, MOSI 7, MISO 8, DC 9, CS 10 | SCLK 6, MOSI 7, **MISO 2, DC 5, CS 8** |
| Touch | CST3530, I2C 0x58 | **FT6336, I2C 0x38**, INT on GPIO3 |
| I2C bus | SDA 0, SCL 1, 400 kHz | **SDA 27, SCL 26, 100 kHz** |
| Helper chip (0x24) | panel reset, touch reset, backlight, amp enable | panel reset, touch reset, backlight, **panel power (EXIO5)** |
| SD card | CS 23, on the display's SPI | **CS 9**, on the display's SPI |
| Battery | not read | **AXP2101** on the I2C bus |
| Status light | none | none (GPIO27 is SDA) |
| USB | native only | native only |

Vendor documentation:
[docs.waveshare.com/ESP32-C5-Touch-LCD-3.5](https://docs.waveshare.com/ESP32-C5-Touch-LCD-3.5).

## Build and install

```bash
pio run -e ws-c5-35 -t upload
pio run -e ws-c5-35-gps -t upload   # with an LC76G GPS on the header
```

Same pioarduino platform and TFT_eSPI C5 patch as the NM-CYD-C5
(`extra_script.py`). If an upload will not start, hold **BOOT**, tap
**RESET**, release BOOT, and try again. The console is the C5's own USB
(`ARDUINO_USB_CDC_ON_BOOT=1`, as on the 2.8"). Upstream's board file sets 0,
which puts `Serial` on UART0; here the console and the web flasher's
clock-setting go over the one USB-C port, so it is 1. If the console stays
silent on a real board, that line in `boards/ws-c5-35.json` is the first
thing to look at.

## What differs from the 2.8"

- **Power-up order.** The helper makes EXIO0, 1 and 5 outputs, brings the
  panel's rail up together with both resets released, then pulses each reset
  with the rail up. Resetting the FT6336 with its rail off leaves it deaf
  (upstream). The backlight stays dark until the first frame is drawn, plus
  150 ms for the glass to catch up.
- **Touch** is upstream's FT6336 driver (`src/ws_c5_touch.cpp`). It reads
  only while INT (GPIO3) is low, opens the I2C bus again for every read (the
  C5's reads fail otherwise), and tries three times before it says "no
  touch". A gap of up to 90 ms between good reads is not a lift. The chip
  reports panel pixels, so the built-in mapping is a pass-through; the
  five-target calibration still runs on first boot, with SKIP.
  `test/ws_c5_touch_test.cpp` checks the read on the desktop.
- **Battery**: the SYSTEM page's BATTERY row and TERMINAL MODE's title bar,
  from the AXP2101 (`81% 4.12V`, `+` while charging, `NONE` with no cell).
- **The frame** is 480×320 in PSRAM, sent by the C5 frame push at 80 MHz,
  the clock upstream ran this panel at on the board (it is rated for 60).

## GPS (`ws-c5-35-gps`)

The header's UART is not connected to the chip, so a UART GPS stays silent.
Waveshare's LC76G also speaks I2C, and the header's SDA and SCL do reach the
chip:

| LC76G | J3 header |
|---|---|
| VCC | 3V3 |
| GND | GND |
| SDA | SDA (GPIO27) |
| SCL | SCL (GPIO26) |

`src/ws_c5_gps.cpp` reads it at 0x50/0x54 twice a second and feeds the CYD
GPS builds' code: positions on SD rows and alerts, the clock from GPS,
WARDRIVE to the card, `GPS STATUS` on the console. Upstream: first fix 38 s
after boot by a window, 6 satellites. No WiGLE upload, as on the Marauder V8.

## Not brought over

- The **speaker** (ES8311 and NS4150B): MuleSkin has no sound layer.
- The **BOOT button** (GPIO28): the firmware's button code assumes GPIO0, as
  on the 2.8", so it is off. The board has a hardware power button.
- SquachMesh (never porting).
