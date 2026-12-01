// MuleSkin-CYD — FT6336 capacitive touch, Waveshare C5 3.5". See ws_c5_touch.h.
// From upstream SquachWatch v1.51.0 (PR #83), adapted there from the PorkChop
// and Marauder C5 bring-up's FT6336 driver; test/ws_c5_touch_test.cpp pins
// its read path.
#if defined(WS_C5_35)
#include "ws_c5_touch.h"
#include <Arduino.h>
#include <Wire.h>

namespace WsTouch {

static const int     SDA_PIN   = 27;
static const int     SCL_PIN   = 26;
static const uint8_t ADDR      = 0x38;
static const uint8_t TD_STATUS = 0x02;   // then 6 bytes of point data from 0x03
static const int     TP_INT    = 3;      // the FT6336's INT (schematic: GPIO3, 10K pull-up)

static bool s_present = false;

static bool ftRead(uint8_t reg, uint8_t* buf, uint8_t len) {
    Wire.beginTransmission(ADDR);
    Wire.write(reg);
    if (Wire.endTransmission(false) != 0) return false;
    // A truncated packet must not turn missing coordinate bytes into zeroes.
    if (Wire.requestFrom((int)ADDR, (int)len) != len) return false;
    for (uint8_t i = 0; i < len; i++) buf[i] = Wire.read();
    return true;
}

bool present() { return s_present; }

bool begin() {
    uint8_t chipId = 0;
    Wire.beginTransmission(ADDR);
    Wire.write(0xA3);                       // CHIPER
    if (Wire.endTransmission(false) == 0) {
        Wire.requestFrom((int)ADDR, 1);
        if (Wire.available()) chipId = Wire.read();
    }
    s_present = (chipId == 0x64);           // the FT6336U's
    Serial.printf("[touch] FT6336 ID 0x%02X %s\n", chipId, s_present ? "(OK)" : "(not found)");

    // Sensitivity: 0x80 (ID_G_THGROUP), LOWER is more sensitive. The chip's
    // default is 22; 12 is upstream's bare-glass value, and read() checks each
    // sample so a low threshold cannot let noise through. Raise it toward
    // 30-40 if a case or a film goes on and phantom touches appear.
    Wire.beginTransmission(ADDR);
    Wire.write(0x80);
    Wire.write(12);
    Wire.endTransmission();

    // Polling mode (0xA4 = 0): INT is then a steady LEVEL, low while a finger
    // is down, and read() asks the chip only then. Polled blind, it answered
    // with stale points: a row selecting itself at boot, taps a row or two off.
    Wire.beginTransmission(ADDR);
    Wire.write(0xA4);
    Wire.write((uint8_t)0x00);
    Wire.endTransmission();
    pinMode(TP_INT, INPUT);
    return s_present;
}

bool read(uint16_t& x, uint16_t& y) {
    // Only on the bus while a finger is actually down (INT low).
    if (digitalRead(TP_INT) != LOW) return false;

    // The C5's early Wire.begin() leaves the controller unable to finish a
    // read (writes ACK, reads return 0), so the bus is opened again for every
    // read and the result checked: one or two points, on the panel. Upstream:
    // "the single hardest bug in the C5 bring-up -- do not remove."
    //
    // Even so a read now and then comes back empty with a finger held still,
    // so it is tried three times inside one poll before it counts as no touch.
    // A finger really lifted fails all three, at the cost of a few reads.
    for (int attempt = 0; attempt < 3; attempt++) {
        Wire.end();
        Wire.begin(SDA_PIN, SCL_PIN, 100000U);

        uint8_t data[7];
        if (ftRead(TD_STATUS, data, 7)) {
            const uint8_t points = data[0] & 0x0F;
            if (points >= 1 && points <= 2) {
                const uint16_t rx = ((uint16_t)(data[1] & 0x0F) << 8) | data[2];
                const uint16_t ry = ((uint16_t)(data[3] & 0x0F) << 8) | data[4];
                if (rx < TFT_WIDTH && ry < TFT_HEIGHT) { x = rx; y = ry; return true; }
            }
        }
    }
    return false;
}

}  // namespace WsTouch
#endif  // WS_C5_35
