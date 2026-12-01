// MuleSkin-CYD -- TFT_eSPI user setup for the MeowKit (MeowKit-S3, the
// retail Kickstarter unit). From upstream SquachWatch v1.51.1.
//
// ESP32-S3-WROOM-1-N16R8 (16 MB QIO flash, 8 MB OPI PSRAM) with a 320x240 IPS
// ST7789 (a 240x320 panel, held landscape), an FT6336 capacitive panel on the
// shared I2C bus (SDA 1, SCL 2), an AXP173 power chip feeding every rail, and
// a PCA9557 I/O expander (0x19) that owns the panel's CHIP SELECT and RESET.
// Neither of those is a GPIO, so TFT_eSPI gets -1 for both: meowkit_board.h
// pulses the reset, and once the SPI bus is up holds CS low for good. The
// panel is the only device on this SPI bus (the board's W25Q64 has its own
// pins, 9-11, and the SD card is SDMMC), so a CS held low costs nothing.
//
// The backlight (GPIO42) is ACTIVE-LOW and not given to TFT_eSPI: main.cpp
// drives it by LEDC with the pin's output inverted (MeowKit::backlightAttach).
//
// Pins from the maker's published v1.0.4 pin map, checked on the unit.
#pragma once

#define USER_SETUP_INFO    "MuleSkin-CYD / MeowKit-S3 / ST7789 320x240"
#define ST7789_DRIVER
#define TFT_WIDTH   240
#define TFT_HEIGHT  320

// The S3's SPI3 ("HSPI"), as upstream's final MeowKit build runs it. Upstream
// moved it off the default SPI2 for its DMA frame push: on SPI2 TFT_eSPI
// quietly turns a TFT_MISO of -1 into TFT_MOSI (Processors/TFT_eSPI_ESP32_S3.h),
// and initDMA() then handed the IDF driver pin 40 as MISO too and rewired it
// (measured upstream 2026-11-29: GPIO_FUNC40_OUT_SEL 0x67 -> 0x66). MuleSkin
// never calls initDMA() -- the S3 boards push with pushSprite() here -- but
// SPI3 is the port the picture was last seen right on, so it stays. Nothing
// else on this board uses SPI3.
#define USE_HSPI_PORT

#define TFT_MISO  -1   // write-only: nothing to read the panel back on
#define TFT_MOSI  40
#define TFT_SCLK  41
#define TFT_CS    -1   // the PCA9557's IO1, held low from MeowKit::panelSelect() on
#define TFT_DC    39
#define TFT_RST   -1   // the PCA9557's IO0, pulsed by MeowKit::begin()

#define LOAD_GLCD
#define LOAD_FONT2
#define LOAD_FONT4
#define SMOOTH_FONT

// TFT_eSPI's own SPI mode for an ST7789 (mode 3) and 80 MHz, the maker's
// write clock. This is what upstream's unit showed a picture on (2026-11-29);
// a clean build with mode 0 at 40 MHz gave a lit but black panel. The working
// image had been built incrementally, and PlatformIO does not recompile
// TFT_eSPI when this force-included header changes -- so after editing
// anything here, delete .pio/build/meowkit before building, or the library
// keeps the old settings and the test proves nothing.
// What the black screen actually needed was the chip select taken low only
// once the SPI bus is up, and the panel initialised again after it
// (MeowKit::panelSelect(), main.cpp).
#ifndef SPI_FREQUENCY
#define SPI_FREQUENCY         80000000
#endif
#define SPI_READ_FREQUENCY    16000000

#define TFT_INVERSION_ON     // reference only: main.cpp's PANEL_NEEDS_INVERSION decides
