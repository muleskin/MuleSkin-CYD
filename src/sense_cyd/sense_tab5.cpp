// MuleSkin-CYD -- HUMAN SENSING on the M5Stack Tab5: the engine behind
// sense_cyd.h, on an M5MonsterC5 plugged into the Tab5's M5-Bus.
//
// Ported from the Monster C5 part of upstream SquachWatch v1.50.0 (52c1c44).
// The Tab5's P4 has no radio, and channel state never crosses the SDIO link
// to its ESP32-C6. Upstream senses through the C6 with an engine of its own
// (sense_tab5.cpp: it joins a network over ESP-Hosted and the C6 runs the
// motion models); that half was not brought over (docs/UPSTREAM.md), and the
// C6 stays the detector's. What is here is the other radio upstream senses
// on: a Monster C5 running the sensing radio's firmware (the Tab5 Monster C5
// CSI Human Sensing project, src/radio/sense_c5.cpp). It senses on its own --
// it parks on the loudest channel it hears, 2.4 or 5 GHz, and fits VITALS'
// chest signal itself -- and prints the same status lines the C6 would over
// a plain serial link, so the Tab5 only listens (include/sense_monster.h).
//
// Looked for once a few seconds after boot (senseTab5Probe) and again
// whenever the screen opens; nothing heard in time and the screen says there
// is no sensing radio. While it senses, main.cpp pauses the detector as it
// does on every board (startUpdateRadio), though the C6 is not needed here.
//
// The motion model is ESP32Marauder's CsiMotionModel (MIT License, Copyright
// (c) 2020 Just Call Me Koko, https://github.com/justcallmekoko/ESP32Marauder),
// running on the Monster C5.
#include "sense_cyd.h"
#if defined(SENSE_CYD_APP) && defined(TAB5)
#include <Arduino.h>
#include <math.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include "sense_store.h"
#include "sense_vitals.h"
#include "sense_monster.h"
#include "theme.h"         // the Monster C5 toasts

volatile uint8_t g_senseConsole = 0;

namespace {

// ---- The Monster C5 on the M5-Bus (the sensing app's sense_proto.h) --------
const int      MON_TX = 37, MON_RX = 38;    // the Tab5's side; the C5's UART0 is TX 11, RX 12
const uint32_t MON_BAUD = 115200;
enum class Src : uint8_t { NONE, PROBING, MONSTER, ABSENT };
Src      s_src = Src::NONE;
bool     s_uart = false;
SenseMonster::LineBuf<200> s_line;
char     s_monInfo[96] = "";
int8_t   s_monBoot = -1;                     // the boot probe: -1 not yet, 0 nobody, 1 a Monster
uint32_t s_probeAt = 0, s_probeFor = 0;      // the screen's own look
uint32_t s_monLines = 0;
bool     s_running = false, s_vitOn = false;
uint8_t  s_mode = SENSE_MODE_OFF;

void note(const char* fmt, ...) {
    char b[160];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    Serial.printf("[sense] %s\n", b);
}

void uartOpen() {
    if (s_uart) return;
    // Ten $S lines a second is ~1 KB/s, and VITALS adds twenty $V: 4 KB is
    // two seconds of slack.
    Serial1.setRxBufferSize(4096);
    Serial1.begin(MON_BAUD, SERIAL_8N1, MON_RX, MON_TX);
    s_uart = true;
    s_line.reset();
}
void uartClose() {
    if (!s_uart) return;
    // Let a last command finish leaving, then let go of the pin we drive:
    // left as a UART pin it holds the Monster's RX, and its own USB-C can no
    // longer reach it (the sensing app's lesson, 2026-11-07).
    Serial1.flush();
    delay(5);
    Serial1.end();
    pinMode(MON_TX, INPUT);
    s_uart = false;
}
void uartSend(const char* c) {
    if (!s_uart || !c) return;
    Serial1.print(c);
    Serial1.print('\n');
}
// Whole lines off the link, at most `budget` characters a call.
template <typename F> void uartPump(int budget, F onLineFn) {
    while (s_uart && budget-- > 0 && Serial1.available()) s_line.feed((char)Serial1.read(), onLineFn);
}
void keepInfo(const char* l) {
    if (!SenseMonster::isInfoLine(l)) return;
    strncpy(s_monInfo, l + 3, sizeof s_monInfo - 1);
    s_monInfo[sizeof s_monInfo - 1] = 0;
}

// ---- SPECTRUM.EXE ---------------------------------------------------------------
// The other boards take the channel's shape straight from the radio; here only
// the Monster's status lines arrive, so the rhythm is read from each line's
// "live" value (how far the latest readings sit from the calibration), ten a
// second: a 128-point FFT of the last 12.8 s, bins 0-31 = 0-2.42 Hz, in dB
// over the room's recent level, one row per line -- the same picture, the
// same calls. (Upstream's, as its Tab5 engine has it.)
const int kSpN = 128, kSpBins = 32, kSpRows = 108;
struct SpecState {
    float ring[kSpN]; uint32_t ringTotal;
    float re[kSpN], im[kSpN];
    float ref; int refN;
    uint8_t rows[kSpRows][kSpBins]; int rowHead, rowCount;
    int peak;
};
SpecState* s_sp = nullptr;
void fft128(float* re, float* im) {
    const int n = kSpN;
    for (int i = 1, j = 0; i < n; i++) {
        int bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) { float t = re[i]; re[i] = re[j]; re[j] = t; t = im[i]; im[i] = im[j]; im[j] = t; }
    }
    for (int len = 2; len <= n; len <<= 1) {
        const float ang = -6.2831853f / len;
        for (int k = 0; k < len / 2; k++) {
            const float wr = cosf(ang * k), wi = sinf(ang * k);
            for (int i = 0; i < n; i += len) {
                const int a = i + k, b = a + len / 2;
                const float vr = re[b] * wr - im[b] * wi, vi = re[b] * wi + im[b] * wr;
                re[b] = re[a] - vr; im[b] = im[a] - vi; re[a] += vr; im[a] += vi;
            }
        }
    }
}
void specPush(float c) {
    if (!s_sp) return;
    SpecState& p = *s_sp;
    p.ring[p.ringTotal % kSpN] = c; p.ringTotal++;
    if (p.ringTotal < (uint32_t)kSpN) return;
    float mean = 0;
    for (int i = 0; i < kSpN; i++) mean += p.ring[(p.ringTotal + i) % kSpN];
    mean /= kSpN;
    for (int i = 0; i < kSpN; i++) {
        p.re[i] = (p.ring[(p.ringTotal + i) % kSpN] - mean) * (0.5f - 0.5f * cosf(6.2831853f * i / (kSpN - 1)));
        p.im[i] = 0;
    }
    fft128(p.re, p.im);
    uint8_t* row = p.rows[p.rowHead];
    float db[kSpBins], srt[kSpBins];
    for (int b = 0; b < kSpBins; b++) db[b] = 10.0f * log10f(p.re[b] * p.re[b] + p.im[b] * p.im[b] + 1e-12f);
    int ns = 0;
    for (int b = 2; b < kSpBins; b++) { int j = ns++; const float v = db[b]; while (j > 0 && srt[j - 1] > v) { srt[j] = srt[j - 1]; j--; } srt[j] = v; }
    const float med = srt[ns / 2];
    // A flat stretch (the radio sends live 0 while it calibrates) is silence,
    // not the room's level: as a reference it made every later row read
    // 100 dB over and the box drew solid white (upstream's bench,
    // 2026-11-17). Dark, and skipped.
    if (med < -90.0f) {
        memset(row, 0, kSpBins); p.peak = -1;
        p.rowHead = (p.rowHead + 1) % kSpRows;
        if (p.rowCount < kSpRows) p.rowCount++;
        return;
    }
    p.ref = p.refN ? p.ref + (med - p.ref) * (p.refN < 90 ? 1.0f / (p.refN + 1) : 0.0033f) : med;
    p.refN++;
    int best = -1; float bestOver = 8.0f;
    for (int b = 0; b < kSpBins; b++) {
        const float over = db[b] - p.ref;
        const float v = (over - 4.0f) * (255.0f / 24.0f);
        row[b] = b < 2 ? 0 : (uint8_t)(v < 0 ? 0 : (v > 255 ? 255 : v));
        if (b >= 2 && over > bestOver) { bestOver = over; best = b; }
    }
    p.peak = best;
    p.rowHead = (p.rowHead + 1) % kSpRows;
    if (p.rowCount < kSpRows) p.rowCount++;
}

// ---- The Monster's lines -----------------------------------------------------
void parse(char* l, uint32_t now) {
    if (!strncmp(l, "$S,", 3)) {
        SenseReport r;
        if (!SenseMonster::parseStatus(l + 3, r, now)) return;
        s_mode = r.mode;
        SenseStore::status(r, now);
        specPush(r.live / 10.0f);
    } else if (!strncmp(l, "$T,", 3)) {
        SenseMonster::Path p;
        if (!SenseMonster::parsePath(l + 3, p, SenseStore::PATHS)) return;
        SenseStore::path(p.idx, p.tag, p.rssi, p.rate, p.score, p.cal, p.rel, now);
    } else if (!strncmp(l, "$V,", 3)) {
        float c1; uint8_t q;
        if (!s_vitOn || !SenseMonster::parseVitals(l + 3, c1, q)) return;
        Vitals::feed(c1, q);
    } else if (SenseMonster::isInfoLine(l)) {
        keepInfo(l);
        note("radio: %s", l + 3);
    } else if (l[0] == '#' || l[0] == '$') {
        if (g_senseConsole || l[0] == '#') Serial.printf("[sense] %s\n", l);
    }
}

// The Monster answered: it senses on its own (it parks on the loudest
// channel it hears, and can hear 5 GHz), so there is nothing to join.
void startMonster() {
    s_src = Src::MONSTER;
    s_mode = SENSE_MODE_PARK;
    s_monLines = 0;
    // VITALS listens rather than joining a network: clear any VITALS network
    // the radio was given (the sensing app does the same).
    uartSend("vitalsnet forget");
    uartSend("info");
    note("HUMAN SENSING on the Monster C5 (M5-Bus): heap %lu", (unsigned long)ESP.getFreeHeap());
    Theme::showToast("MONSTER C5", "Sensing on the Monster", Theme::VAPOR_PINK, 2500);
}

}  // namespace

// ---- sense_cyd.h ---------------------------------------------------------------
void senseCydStart(const char* ssid, const char* pass) {
    (void)ssid; (void)pass;   // the Monster listens; it joins nothing
    if (s_running) return;
    // Running even when it cannot start, as sense_cyd.cpp does, so the loop
    // does not ask again every pass; the screen says why.
    s_running = true;
    if (!s_sp) s_sp = (SpecState*)calloc(1, sizeof(SpecState));
    if (s_sp) { memset(s_sp, 0, sizeof *s_sp); s_sp->peak = -1; }
    s_monInfo[0] = 0;
    uartOpen();
    uartSend("info");
    s_src = Src::PROBING;
    s_probeAt = millis();
    s_probeFor = s_monBoot == 1 ? 5000 : 2500;   // longer for one that answered at boot
    s_mode = SENSE_MODE_JOINING;
    note("looking for a Monster C5 on the M5-Bus (%lu ms)", (unsigned long)s_probeFor);
}

void senseCydStop() {
    if (!s_running) return;
    if (s_vitOn) { uartSend("vitals off"); Vitals::end(); s_vitOn = false; }
    uartClose();
    free(s_sp); s_sp = nullptr;
    if (s_src == Src::MONSTER) note("HUMAN SENSING off: %lu lines from the Monster C5", (unsigned long)s_monLines);
    s_src = Src::NONE;
    s_running = false; s_mode = SENSE_MODE_OFF;
}

void senseCydTick() {
    if (!s_running) return;
    const uint32_t now = millis();
    if (s_src != Src::PROBING && s_src != Src::MONSTER) return;
    uartPump(4096, [&](char* l) {
        if (s_src == Src::PROBING && SenseMonster::isMonsterLine(l)) startMonster();
        if (s_src != Src::MONSTER) return;
        s_monLines++;
        parse(l, now);
    });
    if (s_src == Src::PROBING && now - s_probeAt >= s_probeFor) {
        note("no Monster C5 answered on the M5-Bus: nothing to sense with (the C6 is the detector's)");
        uartClose();
        s_src = Src::ABSENT;
        s_mode = SENSE_MODE_OFF;
    }
    // VITALS: the Monster does the fit and sends $V lines; ask again if they
    // stop (it restarted).
    if (s_src == Src::MONSTER) {
        static uint32_t askAt = 0;
        if (s_vitOn && (!Vitals::lastFrameAt() || now - Vitals::lastFrameAt() > 1500) && now - askAt > 12000) {
            uartSend("vitals on");
            askAt = now;
        }
    }
}

bool        senseCydRunning() { return s_running; }
void        senseCydCommand(const char* cmd) { if (s_running && cmd && s_src == Src::MONSTER) uartSend(cmd); }
// The Monster listens rather than joining, so the screen's "network" is the
// radio: never "", which would offer ADD WIFI (the Tab5 has no network to
// sense through). MOTION's address is made from it (SenseMotion::macFor), so
// it is the same every time.
const char* senseCydNetwork() { return "MONSTER C5"; }
uint16_t    senseCydReason()  { return 0; }
uint16_t    senseCydRetryIn() { return 0; }
uint8_t     senseCydMode()    { return s_mode; }

const char* senseCydRadio() {
    switch (s_src) {
        case Src::MONSTER: return "MONSTER C5";
        case Src::PROBING: return "FINDING RADIO";
        case Src::ABSENT:  return "NO RADIO";
        // Not started yet (the screen's first moments): the look comes next.
        default:           return s_monBoot == 1 ? "MONSTER C5" : "FINDING RADIO";
    }
}
const char* senseCydRadioInfo() { return s_src == Src::MONSTER ? s_monInfo : ""; }

// ---- The boot look ---------------------------------------------------------------
// Once, a few seconds after boot, on whatever screen: open the link, ask the
// radio who it is, listen for six seconds, let go of the pins. A Monster
// running other firmware (JanOS, the MonsterC5 app) sends none of these lines
// and is left alone.
void senseTab5Probe(uint32_t now) {
    static uint32_t openAt = 0;
    if (s_monBoot >= 0 || s_running) return;
    if (!openAt) {
        if (now < 4000) return;
        uartOpen();
        uartSend("info");
        openAt = now ? now : 1;
        return;
    }
    bool found = false;
    uartPump(2048, [&](char* l) { if (SenseMonster::isMonsterLine(l)) { found = true; keepInfo(l); } });
    if (found) {
        s_monBoot = 1;
        // The $I line may still be on its way: one more short wait for it.
        const uint32_t until = millis() + 300;
        while (!s_monInfo[0] && (int32_t)(until - millis()) > 0) { uartPump(512, [&](char* l) { keepInfo(l); }); delay(10); }
        uartClose();
        note("Monster C5 on the M5-Bus: %s", s_monInfo[0] ? s_monInfo : "(no info line)");
        Theme::showToast("MONSTER C5 FOUND", "HUMAN SENSING will use it", Theme::VAPOR_PINK, 3500);
    } else if (now - openAt > 6000) {
        s_monBoot = 0;
        uartClose();
        note("no Monster C5 on the M5-Bus");
    }
}
bool senseTab5MonsterSeen() { return s_monBoot == 1; }

#if SENSE_RICH
void senseCydVitals(bool on) {
    // The Monster fits the chest signal itself and sends $V lines.
    if (on && !s_vitOn && s_running && s_src == Src::MONSTER) {
        if (!Vitals::begin(millis())) { note("VITALS: no memory"); Vitals::end(); return; }
        s_vitOn = true;
        uartSend("vitals on");
        note("VITALS on: the Monster C5 fits the chest signal");
    } else if (!on && s_vitOn) {
        uartSend("vitals off");
        Vitals::end();
        s_vitOn = false;
        note("VITALS off");
    }
}
#endif

int            senseCydSpecRows()    { return s_sp ? s_sp->rowCount : 0; }
int            senseCydSpecRowsMax() { return kSpRows; }
const uint8_t* senseCydSpecRow(int r) {
    if (!s_sp || r < 0 || r >= s_sp->rowCount) return nullptr;
    return s_sp->rows[(s_sp->rowHead - 1 - r + kSpRows * 2) % kSpRows];
}
int   senseCydSpecPeak()  { return s_sp ? s_sp->peak : -1; }
float senseCydSpecBinHz() { return 10.0f / kSpN; }
#endif  // SENSE_CYD_APP && TAB5
