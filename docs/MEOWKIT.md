# MeowKit-S3 — build it yourself

The retail MeowKit (MeowKit-S3, the Kickstarter unit): an ESP32-S3 handheld
with a 320×240 IPS screen, capacitive touch, a joystick, two buttons, an SD
slot and a battery. It builds as `meowkit`. From upstream SquachWatch
v1.51.1, where it was brought up on a retail unit (screen, touch, joystick,
buttons, power button, battery and detection all seen working there).
**Never run on a board here**, so it is not on the web flasher.

## Build and install

```bash
pio run -e meowkit -t upload --upload-port COMxx
```

The one USB-C goes into a small hub with the S3's own USB and a CH340K
behind it; uploads go to the S3's own port (its serial number is the board's
MAC), not the CH340K's. Over the maker's firmware, put it in download mode
first: power it off, unplug it, hold BOOT through the hole in the back, hold
the power button 1–2 s, let go of power and then BOOT, plug the USB-C in. The
screen stays dark and a new COM port appears. After the first install,
uploads reset it by themselves. If the board stays dark after an upload,
`python -m esptool --chip esp32s3 --port COMxx --before no-reset --after
watchdog-reset read-mac` starts it (upstream).

**Back the maker's firmware up first** if you may want it back: all 16 MB, in
download mode. Upstream's notes on reading it whole (it stalls at a few
sectors; read 1 MB pieces, and any 64 KB piece that stalls with `--no-stub`)
are in SquachWatch's `docs/MEOWKIT.md`.

**The first boot cleans up after the maker's firmware.** Its settings, its
WiFi store (the network and password it was given, in the clear) and its
radio calibration sit in the old settings area at 0x9000, and MuleSkin's
first boot on its own partition table moves whatever is there into its store
(`nvs_move.cpp`). Its app also lies across MuleSkin's black box and crash
summary. So when the store holds none of MuleSkin's own settings and no mark
of a first boot, `MeowKit::firstInstallClean()` erases the store, the black
box and the crash summary once and leaves the mark. A board already running
MuleSkin keeps its settings. The console says what it erased (namespace
names only, never values).

## Controls

| Control | Does |
|---|---|
| Touch | everything, as on every touch board |
| Joystick | the cursor to the stop that way on the screen (held, it repeats) |
| A | press where the cursor is (held is a long press). With the cursor hidden, the first press only shows it |
| B | BACK; held, HOME |
| Power, short press | POCKET MODE: screen off; another press turns it back on |
| Power, long press | off (the power chip's own; press it again to turn on) |

The joystick goes the T-Deck trackball's way (`SQW_TRACKBALL`): to the stop
in that direction, as upstream v1.51.1's ball does, where upstream's MeowKit
steps to the previous or next stop. Landscape only, the rotate button hidden.
Touch reports panel pixels, so there is no first-boot calibration (SETTINGS
can still run one). `TBALL` on the console traces the keys; `MEOW` reads the
expander and power chip back.

## Hardware

From the maker's v1.0.4 pin map, as upstream checked it on a unit.

| Part | Pins |
|---|---|
| Module | ESP32-S3-WROOM-1-N16R8: 16 MB QIO flash, 8 MB OPI PSRAM |
| ST7789 IPS 240×320, held landscape | SPI MOSI 40, SCLK 41, DC 39, no MISO, on SPI3. **CS and RESET are on the PCA9557** (IO1, IO0). Inversion on, rotation 3, SPI mode 3, 80 MHz |
| Backlight | GPIO42, PWM, **active low**: LEDC with the pin's output inverted |
| I2C (shared) | SDA 1, SCL 2, 100 kHz |
| AXP173 power chip | 0x34: the 3.3 V rails, the battery (voltage and charge flag), the power button |
| PCA9557 I/O expander | 0x19: IO0 LCD reset, IO1 LCD CS, IO2 W25Q64 CS, IO3 speaker amp enable (kept off), IO6 touch reset |
| FT6336 touch | 0x38 |
| SD card | SDMMC 1-bit: CLK 47, CMD 48, D0 21 |
| Status light | one WS2812 on GPIO38 |
| Joystick | up 12, down 18, left 17, right 8 (to ground, pulled up) |
| Buttons | A 6, B 4 (to ground, pulled up) |

The bring-up order matters (`src/meowkit_board.cpp`): the AXP173's rails,
then the expander and the panel's reset, then the SPI bus (a first
`tft.init()`), and only then the panel's chip select and a second
`tft.init()`. The panel is alone on its bus, so its chip select stays low.
Selected before the bus was up, upstream's panel stayed lit but black.

**After editing `include/meowkit_user_setup.h`, delete `.pio/build/meowkit`
before building**: PlatformIO does not recompile TFT_eSPI when a
force-included header changes (upstream lost an afternoon to it).

## Not brought over

- The **speaker** (ES8311 and NS4150B): MuleSkin has no sound layer. The
  amplifier stays off.
- Upstream's **DMA frame push**: MuleSkin's S3 boards push with
  `pushSprite()`, about 24 ms a frame at 80 MHz here (upstream measured it
  before its DMA push: about 30 fps).
- Upstream's `tools/flash_known.py` entry: that table is this project's own
  boards by MAC, and upstream's is upstream's unit.
- The microphones, RTC, IMU, IR, NFC and the W25Q64 (upstream does not use
  them either).
