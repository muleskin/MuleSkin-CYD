// MuleSkin-CYD — FT6336 capacitive touch on the Waveshare ESP32-C5-Touch-LCD-3.5.
//
// I2C only (0x38) on the board's shared bus (SDA 27 / SCL 26). Its reset and
// the panel's power belong to the CH32V003 helper (waveshare_c5_board.h),
// whose WsC5::begin() has already powered it and pulsed its reset by the time
// setup() gets here. Reports panel pixels in the native portrait frame
// (0..319 x 0..479). From upstream SquachWatch v1.51.0 (PR #83 by
// slickrick773), where it was brought up on the board; the C5 needs the bus
// re-opened on each read (see read()).
#pragma once
#include <stdint.h>

namespace WsTouch {
    // Sets the FT6336's sensitivity and its INT line's mode. True if it
    // answered with its chip ID. Call once from setup(), after WsC5::begin().
    bool begin();
    bool present();
    // One contact, in panel pixels. False when no finger is down, or when
    // the read failed or came back short or off the panel.
    bool read(uint16_t& x, uint16_t& y);
}
