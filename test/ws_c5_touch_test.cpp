// MuleSkin-CYD — the Waveshare C5 3.5"'s FT6336 read path, off the device.
//
// From upstream SquachWatch v1.51.0's test/ws_c5_touch_read_test.py, as one
// of this suite's C++ tests. What it guards: a short I2C packet must be
// thrown away, not read as zeroes -- a zero-filled coordinate is a tap at the
// panel's top-left corner that nobody made. And the read's other two rules:
// a failed read is tried three times inside one poll before it counts as no
// touch, and with the INT line high the bus is not touched at all.
//
// The driver is compiled in here against a Wire that hands out scripted
// packets (the sim's Wire.h only ever says "nothing there"): the sim's
// headers go in first, and the names the driver calls are pointed at the
// fakes before its source is included.
#include "test_util.h"
#include <Arduino.h>
#include <Wire.h>
#include <vector>

struct FtWire {
    std::vector<std::vector<uint8_t>> packets;   // one per requestFrom(), in order
    std::vector<uint8_t> packet;
    unsigned reads = 0, pos = 0;
    void beginTransmission(int) {}
    size_t write(uint8_t) { return 1; }
    int endTransmission(bool = true) { return 0; }
    int requestFrom(int, int) {
        packet = reads < packets.size() ? packets[reads] : std::vector<uint8_t>{};
        ++reads; pos = 0; return (int)packet.size();
    }
    int available() { return pos < packet.size(); }
    int read() { return available() ? packet[pos++] : -1; }
    void end() {}
    bool begin(int, int, uint32_t) { return true; }
};
static FtWire g_ftWire;
static int    g_irq = LOW;
static int ftDigitalRead(uint8_t) { return g_irq; }

#define Wire g_ftWire
#define digitalRead ftDigitalRead
#include "../src/ws_c5_touch.cpp"
#undef Wire
#undef digitalRead

int main() {
    suite("FT6336 on the Waveshare C5 3.5\" (ws_c5_touch.cpp)");
    uint16_t x = 999, y = 999;
    // A finger at (123, 300): one point, x high/low, y high/low.
    const std::vector<uint8_t> valid = {1, 0, 123, 1, 44, 0, 0};

    bool shortOk = true;
    for (unsigned length = 0; length < 7; ++length) {
        g_ftWire = FtWire{}; g_irq = LOW;
        g_ftWire.packets.assign(3, std::vector<uint8_t>(valid.begin(), valid.begin() + length));
        if (WsTouch::read(x, y) || x != 999 || y != 999 || g_ftWire.reads != 3) shortOk = false;
    }
    ck("a short packet is no touch, x/y untouched, three tries", shortOk);

    g_ftWire = FtWire{}; g_ftWire.packets = {{1}, valid};
    const bool got = WsTouch::read(x, y);
    ck("a failed read is tried again in the same poll", got && g_ftWire.reads == 2);
    ck("and the retry's point is the finger's (123, 300)", x == 123 && y == 300);

    g_ftWire = FtWire{}; g_irq = HIGH;
    ck("INT high: no touch, and the bus is left alone", !WsTouch::read(x, y) && g_ftWire.reads == 0);

    g_ftWire = FtWire{}; g_irq = LOW;
    g_ftWire.packets.assign(3, {1, 1, 64, 0, 0, 0, 0});   // x = 320: one past the panel
    ck("a point off the panel is no touch", !WsTouch::read(x, y));

    g_ftWire = FtWire{}; g_irq = LOW;
    g_ftWire.packets.assign(3, {0, 0, 10, 0, 10, 0, 0});  // no points reported
    ck("zero points is no touch", !WsTouch::read(x, y) && g_ftWire.reads == 3);

    return report();
}
