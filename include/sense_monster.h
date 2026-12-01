// MuleSkin-CYD -- the Monster C5's lines on the Tab5's M5-Bus (upstream
// SquachWatch v1.50.0, 52c1c44; the sensing radio's sense_proto.h).
//
// An M5MonsterC5 running the sensing radio's firmware senses the room on its
// own (it parks on the loudest channel it hears, 2.4 or 5 GHz, and fits
// VITALS' chest signal itself) and prints text lines at 115200 baud:
//   $S,up,score,state,rate,chan,band,rssi,rel,cal,targets,mode,amp,phase,corr,live,dropped,presence
//   $T,idx,MMMM,rssi,rate,score,cal,rel      a path (SCOPE's spokes)
//   $V,up,c1x1e4,c2x1e4,n,q                  a VITALS chest-signal sample
//   $I,firmware,MAC,...                      who it is (the reply to "info")
//   # a note
// The Tab5 sends it one-line commands: info, park auto, vitals on|off,
// vitalsnet forget, cal, ... (main.cpp's SENSE <cmd> passes them through).
//
// The framing and the parsing, free of the board, so test/sense_monster_test
// runs them. The engine is src/sense_cyd/sense_tab5.cpp.
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "sense_cyd.h"

namespace SenseMonster {

// Whole lines off the link, a character at a time. CR or LF ends a line; a
// line longer than the buffer is thrown away whole, not cut.
template <size_t N> struct LineBuf {
    char     buf[N];
    uint16_t len = 0;
    bool     overlong = false;
    // Calls onLine(char*) for each finished line. The line is the buffer's:
    // the callee may cut it up, but not keep it.
    template <typename F> void feed(char c, F onLine) {
        if (c == '\n' || c == '\r') {
            if (len && !overlong) { buf[len] = 0; onLine(buf); }
            len = 0; overlong = false;
        } else if (overlong) {
            // the rest of a line too long to keep
        } else if (len < N - 1) {
            buf[len++] = c;
        } else {
            overlong = true; len = 0;
        }
    }
    void reset() { len = 0; overlong = false; }
};

// A line only the sensing radio's firmware sends: a Monster running other
// firmware (JanOS, the MonsterC5 app) sends none, and is left alone.
inline bool isMonsterLine(const char* l) {
    return l && l[0] == '$' && (l[1] == 'S' || l[1] == 'I') && l[2] == ',';
}
inline bool isInfoLine(const char* l) { return l && l[0] == '$' && l[1] == 'I' && l[2] == ','; }

// Cuts s at its commas, in place. The number of fields, at most cap.
inline int fields(char* s, char** f, int cap) {
    int n = 0;
    while (s && n < cap) { f[n++] = s; s = strchr(s, ','); if (s) *s++ = 0; }
    return n;
}

#if defined(SENSE_CYD_APP)
// A $S line's body (after "$S,") into a status. False if too short. The
// radio's mode (2 joined, 1 parked) becomes SENSE_MODE_*.
inline bool parseStatus(char* body, SenseReport& r, uint32_t now) {
    char* f[20];
    if (fields(body, f, 20) < 17) return false;
    r = SenseReport();
    r.upMs = now;
    r.score = (uint8_t)atoi(f[1]); r.state = (uint8_t)atoi(f[2]); r.rate = (uint16_t)atoi(f[3]);
    r.chan = (uint16_t)atoi(f[4]); r.band = (uint8_t)atoi(f[5]); r.rssi = (int8_t)atoi(f[6]);
    r.rel = (uint8_t)atoi(f[7]); r.cal = (uint8_t)atoi(f[8]);
    const uint8_t m = (uint8_t)atoi(f[10]);
    r.mode = m == 2 ? SENSE_MODE_STA : (m == 1 ? SENSE_MODE_PARK : SENSE_MODE_JOINING);
    r.live = (uint16_t)atoi(f[14]); r.drop = (uint32_t)strtoul(f[15], nullptr, 10); r.presence = atoi(f[16]) != 0;
    return true;
}
#endif

// A $T line's body: path idx (< paths), its address tag (hex), rssi, rate,
// score, cal, rel. False if short or out of range.
struct Path { uint8_t idx; uint16_t tag; int8_t rssi; uint16_t rate; uint8_t score, cal, rel; };
inline bool parsePath(char* body, Path& p, int paths) {
    char* f[8];
    if (fields(body, f, 8) < 7) return false;
    const int i = atoi(f[0]);
    if (i < 0 || i >= paths) return false;
    p.idx = (uint8_t)i; p.tag = (uint16_t)strtoul(f[1], nullptr, 16); p.rssi = (int8_t)atoi(f[2]);
    p.rate = (uint16_t)atoi(f[3]); p.score = (uint8_t)atoi(f[4]); p.cal = (uint8_t)atoi(f[5]); p.rel = (uint8_t)atoi(f[6]);
    return true;
}

// A $V line's body: the chest signal (c1 x 1e4) and its quality.
inline bool parseVitals(char* body, float& c1, uint8_t& q) {
    char* f[6];
    if (fields(body, f, 6) < 5) return false;
    c1 = atol(f[1]) / 10000.0f;
    q = (uint8_t)atoi(f[4]);
    return true;
}

// The firmware version from the $I line's body: everything before its
// first comma ("--" for none).
inline void firmwareOf(const char* info, char* out, size_t n) {
    if (!n) return;
    size_t k = 0;
    if (info) while (info[k] && info[k] != ',' && k < n - 1) { out[k] = info[k]; k++; }
    out[k] = 0;
    if (!k && n >= 3) { out[0] = '-'; out[1] = '-'; out[2] = 0; }
}

// The band for the screen: "5" when the radio says 5 GHz, else "2.4" (the
// board's own radio, which does not say, is 2.4 GHz).
inline const char* ghz(uint8_t band) { return band == 5 ? "5" : "2.4"; }

}  // namespace SenseMonster
