// MuleSkin-CYD -- the MeowKit-S3's board glue (env:meowkit). From upstream
// SquachWatch v1.51.1, where it was brought up on a retail unit.
//
// Everything on this board that is not a plain GPIO sits on one I2C bus
// (SDA 1, SCL 2, 100 kHz), and two chips on it decide whether anything else
// works at all:
//
//   AXP173 (0x34)  the power chip. DCDC1 and LDO2/3/4 feed the board's 3.3 V
//                  rails, the battery is its, and its PEK input is the power
//                  button (a short press is an interrupt flag; a long press
//                  is the chip's own power-off, in hardware).
//   PCA9557 (0x19) an 8-bit I/O expander holding the lines the S3 ran out of:
//                  IO0 panel reset, IO1 panel chip select, IO2 the W25Q64's
//                  chip select, IO3 the speaker amplifier's enable (NS4150B,
//                  active high; kept off -- MuleSkin has no sound), IO6 the
//                  touch controller's reset.
//
// Also on the bus: FT6336 touch 0x38, ES8311 codec 0x18, ES7210 mic ADC 0x41,
// PCF8563 RTC 0x51, BMI270 IMU 0x68, SHT30 0x44, ST25R3916 NFC 0x50. Only the
// touch is used here.
//
// The order matters: rails first, then the expander and the panel's reset
// (MeowKit::begin(), before tft.init()), then -- with the SPI bus up -- the
// panel's chip select (MeowKit::panelSelect()) and tft.init() once more. The
// panel has no other way to be selected.
#pragma once
#include <stdint.h>
#include <stddef.h>

namespace MeowKit {

// Pins that are real GPIOs (the maker's v1.0.4 map, checked on the unit).
static const int PIN_SDA = 1, PIN_SCL = 2;
static const int PIN_BL = 42;                       // active LOW
static const int PIN_BTN_A = 6, PIN_BTN_B = 4;      // active low, pulled up
static const int PIN_JOY_UP = 12, PIN_JOY_DOWN = 18, PIN_JOY_LEFT = 17, PIN_JOY_RIGHT = 8;
static const int PIN_SD_CLK = 47, PIN_SD_CMD = 48, PIN_SD_D0 = 21;
static const int PIN_LED = 38;                      // one WS2812

// Rails, expander, panel reset, touch reset. Leaves the panel DESELECTED and
// the backlight dark. Returns false if the power chip or the expander did not
// answer (the screen will not come up then; the console says which).
bool begin();

// The panel's chip select low, for good. Only once the SPI bus is up: until
// then the clock pin is not yet the bus's, and whatever it does on the way
// would reach a selected panel as a stray bit. Run tft.init() again after
// it, so the panel's set-up is the first thing it hears.
void panelSelect();

// MEOW on the console: the expander's and the power chip's registers, the
// battery's raw reading, and the bus scan.
void report();

// The backlight on LEDC channel `ch`, with the pin's output inverted in the
// GPIO matrix, so the firmware's usual duty (0 off .. 255 full) is right on
// an active-low pin and every existing ledcWrite() needs no change.
void backlightAttach(uint8_t ch);

// The AXP173's battery: false with no cell. `charging` is the chip's own
// charge flag, not a guess.
bool battery(uint8_t& pct, bool& charging);
void batteryLine(char* out, size_t n);   // "81% 4.12V", "USB", or "NONE"

// True once per short press of the power button (the AXP173's PEK flag),
// read at most every 100 ms; clears the flag.
bool powerButtonPressed(uint32_t now);

// Every address that answers on the bus, on the console. For bring-up.
void scanBus();

// The first boot after installing over the maker's firmware. The retail unit
// ships with it, and a USB install only writes MuleSkin's own regions, so two
// things of the maker's are left behind:
//   - its NVS, in the old 20 KB at 0x9000: its own settings, the IDF's WiFi
//     store (the owner's saved network and password, in the clear) and PHY
//     calibration. MuleSkin's first boot on its own table copies whatever is
//     there into its store (nvs_move.cpp), so it all lands among MuleSkin's
//     settings;
//   - its app, 12.5 MB from 0x10000, right across MuleSkin's black box
//     (0x810000) and crash summary (0x830000).
// When NVS holds none of MuleSkin's namespaces and no mark of a first boot
// already done, NVS, the crash summary and the black box are erased, once,
// and the mark is written. A board that already runs MuleSkin keeps its
// settings. Call it in setup() after NvsMove::run() and before anything else
// opens NVS -- which is before the console is up, so what it did is printed
// later, by firstInstallReport().
void firstInstallClean();
void firstInstallReport();

}  // namespace MeowKit
