// MuleSkin-CYD — Waveshare ESP32-C5-Touch-LCD-2.8 and -3.5: the boards' I2C side.
//
// Two chips on one I2C bus that the rest of the firmware never has to know
// about:
//
//   - A CH32V003 helper MCU at 0x24, running Waveshare's own firmware (it ships
//     programmed). It owns the panel's RESET line (EXIO1), the touch chip's
//     RESET (EXIO0) and the BACKLIGHT, which is its PWM output -- there is no
//     backlight GPIO on either board. On the 2.8" EXIO3 is the speaker
//     amplifier's enable; on the 3.5" EXIO5 is the panel's power. Nothing
//     shows on the panel until this has been spoken to.
//   - The touch controller: a CST3530 at 0x58 on the 2.8" (32-bit register
//     addresses, INT on GPIO5, polled), an FT6336 at 0x38 on the 3.5"
//     (ws_c5_touch.h).
//
// The bus is SDA 0 / SCL 1 at 400 kHz on the 2.8", SDA 27 / SCL 26 at 100 kHz
// on the 3.5" (WS_C5_35), where it runs over the panel's flex.
//
// Register map and timings from Waveshare's Arduino examples
// (github.com/waveshareteam/ESP32-C5-Touch-LCD-2.8, examples/arduino/01_exio
// and 06_lvgl_demo); the 3.5"'s power-up order from upstream SquachWatch
// v1.51.0 (PR #83), brought up there on the board. The QMI8658, PCF85063,
// SHTC3 and ES8311 share the bus and are left alone; so is the 3.5"'s AXP2101,
// except for its battery reading (main_boards.inc).
#pragma once
#include <stdint.h>

namespace WsC5 {
    // Brings Wire up and the helper chip to a known state: every EXIO an
    // output, both resets released, amplifier off (2.8") or the panel's power
    // on (3.5"), backlight off. Then pulses the panel's reset (and on the
    // 3.5" the touch chip's too). Call BEFORE tft.init() -- TFT_RST is -1
    // here, so the library cannot reset the panel itself. True if the helper
    // answered.
    bool begin();
    // 0..255, 255 brightest -- the firmware's own convention. The helper takes
    // 0..255 too, but on the 2.8" Waveshare's driver never sends more than
    // 97%; neither does this. The 3.5" takes the duty as it is, as upstream
    // ran it.
    void setBacklight(uint8_t duty);
    // Pulses the touch chip's reset (EXIO0) with Waveshare's timings.
    bool resetTouch();
}

#if !defined(WS_C5_35)
namespace Cst3530 {
    // Pulses the touch reset through the helper and probes 0x58. Call after
    // WsC5::begin(). True if the controller answered.
    bool begin();
    bool present();
    // One contact, in the controller's own (panel-portrait) units. False when
    // no finger is down.
    bool read(uint16_t& x, uint16_t& y);
}
#endif
