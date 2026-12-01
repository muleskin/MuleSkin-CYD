// TFT_eSPI setup for the Waveshare ESP32-C5-Touch-LCD-3.5: an ESP32-C5 with a
// 3.5" 320x480 ST7796 on SPI, the SD card on the same bus, and capacitive
// touch (FT6336) on I2C -- so no TOUCH_CS here, and the XPT2046 path is never
// compiled in. From upstream SquachWatch v1.51.0 (PR #83 by slickrick773),
// where it was brought up on the board. Pins per Waveshare's
// ESP32-C5-Touch-LCD-3.5 documentation:
//   SCLK 6, MOSI 7, MISO 2 (the NM-CYD-C5's three bus pins), DC 5, CS 8.
//   SD card chip select 9 -- see sd_log.cpp.
// Reset and backlight are NOT GPIOs on this board: both belong to the
// CH32V003 helper at I2C 0x24 (see waveshare_c5_board.h), so TFT_RST is -1
// and TFT_BL is left undefined, and main.cpp resets the panel and drives the
// backlight through the helper, as on the 2.8".
#define USER_SETUP_INFO "MuleSkin-CYD / Waveshare ESP32-C5-Touch-LCD-3.5 / ST7796"

#define ST7796_DRIVER
// Portrait native (320 wide x 480 tall glass), turned landscape at runtime
// like the other 480x320 boards.
#define TFT_WIDTH   320
#define TFT_HEIGHT  480
// Inversion on (Waveshare's own init sends 0x21), seen right upstream. The
// inversion that actually reaches the panel is main.cpp's
// PANEL_NEEDS_INVERSION; this line is for the library's own init.
#define TFT_INVERSION_ON
#define TFT_RGB_ORDER TFT_BGR

#define TFT_MISO  2
#define TFT_MOSI  7
#define TFT_SCLK  6
#define TFT_CS    8
#define TFT_DC    5
#define TFT_RST   -1

#define LOAD_GLCD
#define LOAD_FONT2
#define LOAD_FONT4
#define LOAD_FONT6
#define LOAD_FONT7
#define LOAD_FONT8
#define LOAD_GFXFF
#define SMOOTH_FONT

// As on the NM-CYD-C5, this number reaches nothing on the frame push path:
// frame_push.cpp drives the bus itself, at 80 MHz from the PLL (see
// nmcydc5_user_setup.h) -- the clock upstream ran this panel at on the board,
// above its rated 60 MHz. This is only TFT_eSPI's own init-time writes.
#ifndef SPI_FREQUENCY
#define SPI_FREQUENCY  40000000
#endif
#define SPI_READ_FREQUENCY  20000000
