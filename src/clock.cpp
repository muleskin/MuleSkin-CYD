// MuleSkin-CYD — wall-clock time. See clock.h.
#include "clock.h"
#include "tag_ring.h"   // RING NAME on the console
#include "serial_flush.h"
#include "security.h"   // a locked device takes no console commands
#include "ota_wifi.h"    // the WIFI command lists the saved networks
#include "nvs_backup.h"  // NVS EXPORT / SET / RESTART: the web flasher's settings backup
#include "detection.h"   // WINDOW N, for the bench; RADIO
#if defined(SENSE_CYD_APP)
#include "sense_cyd.h"   // SENSE <cmd>
#endif
#if defined(MEOWKIT)
#include "meowkit_board.h"   // MEOW: the board's expander and power chip, read back
#endif
#if defined(ARDUINO_ARCH_ESP32) && !defined(SQW_NO_RADIO)
#include <esp_phy_init.h> // RADIO FULLCAL (not on the Tab5: the P4 has no radio of its own)
#endif
#include "flood_bench.h" // FLOOD N, for the bench (a no-op outside FLOOD_BENCH builds)
#include "settings.h"
#include "ignore_list.h"  // IGNORE LIST / ADD / DEL: the web flasher's ignore list
#include "muleskin_art_row.h"   // ARTBENCH, on bench builds
void benchAwayDays(const uint8_t mac[6]);   // main.cpp: DAYSFAKE, on bench builds
#include "blackbox.h"    // BLACKBOX dumps it
#include "ota_core.h"    // VERTEST, on bench builds
#include "frame_push.h"  // PUSH, the frame-push switch
#include "fast_sprite.h" // FAST, the sprite fast-path switch
#include "ui_clear.h"    // PACE, the mascot step clock
#include "draw_band.h"   // BAND, the 3.5in row gate
#include "muleskin.h"     // TEMPO, his durations
#include "lora_sniffer.h" // LORA ..., the radio (a no-op on a board without one)

// RUNTIME: main.cpp lists how long the last few boots ran.
volatile bool g_consoleRuntime = false;
#if defined(ARDUINO_ARCH_ESP32) && !defined(TWATCH_S3)
extern volatile bool g_consoleCharge;   // main_charge.inc: CHARGE, the CYDs' charge mode
#endif

// PRIM, on every build: main.cpp runs the primitive benchmark on its next pass.
extern volatile bool g_benchPrimNow;
#if defined(ARDUINO_ARCH_ESP32)
// MEM reads the board itself: FreeRTOS for the stacks, NVS for the store.
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <nvs.h>
#include <nvs_flash.h>
#include <esp_heap_caps.h>
#endif
#include <Arduino.h>
#include <Preferences.h>
#include <time.h>
#include <sys/time.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>   // strncasecmp
#if defined(ARDUINO_ARCH_ESP32)
#include <WiFi.h>
#include <WiFiUdp.h>
#endif

#ifdef BENCH_TOOLS
// Set by UPDATE NOW below, acted on by main.cpp's loop, which owns it.
extern volatile bool g_benchUpdateNow;
extern volatile bool g_benchAlertPush;
volatile uint32_t g_advDumpUntil = 0;     // ADVDUMP: detection.cpp prints tracker adverts until then
extern volatile bool g_benchUpdateStop;
#endif
// INVERT and ROT: the colour-check toggles and the corner rotate button,
// from the console, for bringing up a panel nobody can read yet.
extern volatile bool g_consoleInvert;
extern volatile bool g_consoleAdc;
extern volatile bool g_consoleXyzzy;
extern volatile bool g_consoleLegend;
extern volatile bool g_consoleSelfTest;
extern volatile bool g_consoleBtUpdate; // UPDATE BT (main.cpp)
extern volatile int8_t g_consolePush;    // PUSH OFF / ON / TEST (main.cpp)
extern volatile bool g_consoleWho;       // WHO (main.cpp)
extern volatile bool g_consoleRing;      // RING, the tracker heard most recently (main.cpp)
#if defined(SQW_TRACKBALL)
// TBALL: the T-Deck trackball's edges on the console, on or off; TBALL n:
// how many edges make one step (main_keycursor.inc, smallKeysRead).
extern volatile uint8_t g_ballEdgesPerStep;
extern volatile bool    g_ballTrace;
void tdeckBallStatus();   // the counts and the lines' levels, after either
#endif
#if SQW_DEVTOOLS
#include "shake.h"   // IMU: the BMI270's excursions on the console
// The dev builds' console keys and screenshot (main_keycursor.inc's
// devKeysMerge, and main.cpp's devShotDump). Never in a release. (Upstream v1.42.)
extern volatile uint8_t  g_devKey;
extern volatile uint16_t g_devKeyMs;
extern volatile bool     g_devShot;
extern char              g_devType[48];
extern volatile uint8_t  g_devTypeAt, g_devTypeN;
#endif
extern volatile bool g_liveOn;   // LIVE ON / OFF (detection.cpp printLive)
extern volatile bool g_consoleOutfitSet;
extern volatile bool g_consoleAura;
extern volatile int8_t g_consoleOutfit;
extern volatile bool g_consolePins;
extern volatile bool g_consoleI2c;
extern volatile bool g_consoleWatchTest;
extern volatile bool g_consoleRotate;
extern volatile bool g_consoleBatt;
extern volatile bool g_consoleBattLog;
extern volatile bool g_consoleRadioTest;
extern volatile bool g_consolePmu;
extern volatile uint8_t g_consoleGps;
extern volatile int32_t g_consoleFakeLat7, g_consoleFakeLon7;
#if SQW_WIGLE_UPLOAD
extern volatile char g_consoleWigleKey[128];   // WIGLEKEY's value, for main_gps.inc
#endif
extern volatile bool g_consoleRtc;
extern volatile bool g_consoleBuzz;
extern volatile bool g_consoleMotion;
extern volatile bool g_consoleXtal;
extern volatile bool g_consoleHeal;

namespace Clock {

// 2025-01-01. An ESP32 that has never been told the time reports 1970, and
// a mistyped command is usually either tiny or enormous, so one threshold
// screens out both the unset case and the fat-fingered one.
static const uint32_t kPlausible = 1735689600u;

static Preferences s_prefs;
static bool        s_begun    = false;
static bool        s_synced   = false;
static uint32_t    s_syncMs   = 0;       // millis() of the last network answer
static uint32_t    s_born     = 0;
static uint32_t    s_greeted  = 0;
static uint32_t    s_mileSaid = 0;
static bool        s_guess    = false;   // running from the note to self
static uint32_t    s_lastNote = 0;       // millis() of the last note written
#if defined(ARDUINO_ARCH_ESP32)
// The guess outlives a restart the same way the time it guessed does. It did
// not: the note's time stayed in the system clock across the next restart,
// and that boot, finding a clock already set, took it as a real one -- a
// board ran ten and a half hours slow, trusted (upstream SquachWatch found
// it, 2026-10-12, v1.36.0). Here it matters more: the away days and TODAY
// count by the date. RTC RAM keeps the flag next to the time it describes.
static const uint32_t GUESS_MAGIC = 0x6E55E550u;
RTC_NOINIT_ATTR static uint32_t s_guessWord;
#endif
static void setGuess(bool g) {
    s_guess = g;
#if defined(ARDUINO_ARCH_ESP32)
    s_guessWord = g ? GUESS_MAGIC : 0u;
#endif
}
// Hourly: the note only bounds a cold boot's guess, and every write is a
// slot in a 20 KB store (see DetectionEngine::saveLifetime).
static const uint32_t NOTE_EVERY_MS = 60u * 60u * 1000u;

#if !defined(ARDUINO_ARCH_ESP32)
// The emulator: MULESKIN_EPOCH in the environment pins the clock to a moment
// (moving forward with millis() from there), so a one-shot screen renders
// the same at any hour. Without it the host's real clock is used.
static uint32_t s_simEpoch = 0, s_simMs0 = 0;
static bool     s_simInit  = false;
static void simInit() {
    if (s_simInit) return;
    s_simInit = true;
    const char* e = getenv("MULESKIN_EPOCH");
    if (e && *e) { s_simEpoch = (uint32_t)strtoul(e, nullptr, 10); s_simMs0 = millis(); }
}
#endif

static uint32_t rawNow() {
#if !defined(ARDUINO_ARCH_ESP32)
    simInit();
    if (s_simEpoch) return s_simEpoch + (millis() - s_simMs0) / 1000u;
#endif
    return (uint32_t)time(nullptr);
}

// Deliberately backed by the system clock rather than by a variable of our
// own. settimeofday puts it in the RTC domain, which keeps counting across
// a software reset -- so a watchdog reboot, a panic, or the SD-card boot
// loop does not take the time with it. A private static would.
// A clock this far past the build is not set, it is stale: an ESP32-S3
// keeps its system time across resets while the battery keeps it powered,
// and the T-Watch arrived believing it was 2064 from whatever the factory
// firmware left in the RTC. Trusted, that would have blocked every real
// time offer (the mesh only corrects a clock that is NOT trusted). Six
// years past the build date is the line.
static uint32_t farFuture() {
    static uint32_t limit = 0;
    if (!limit) {
        const char* d = __DATE__;          // "Sep 22 2026"
        const int year = atoi(d + 7);
        limit = (uint32_t)((year - 1970 + 6) * 365.25 * 86400.0);
    }
    return limit;
}
bool isSet() {
    const uint32_t t = rawNow();
    return t > kPlausible && t < farFuture();
}
bool trusted() { return isSet() && !s_guess; }
bool guessed() { return isSet() && s_guess; }

uint32_t nowEpoch() {
    const uint32_t t = rawNow();
    return (t > kPlausible && t < farFuture()) ? t : 0u;
}

// The first time this board knows the date, that date is kept: it is the
// day MuleSkin counts from.
static void noteKnown() {
    if (!s_begun || s_born) return;
    s_born = nowEpoch();
    if (s_born) s_prefs.putUInt("born", s_born);
}

static void writeSystemClock(uint32_t epoch) {
#if defined(ARDUINO_ARCH_ESP32)
    struct timeval tv;
    tv.tv_sec  = (time_t)epoch;
    tv.tv_usec = 0;
    settimeofday(&tv, nullptr);
#else
    // The emulator keeps its own epoch (see rawNow): the host's clock is not
    // ours to set, and the browser build has no settimeofday to link at all.
    simInit();
    s_simEpoch = epoch; s_simMs0 = millis();
#endif
}

static void (*s_onSet)(uint32_t) = nullptr;
void onSet(void (*fn)(uint32_t)) { s_onSet = fn; }

bool setEpoch(uint32_t epoch) {
    if (epoch <= kPlausible) return false;
    // A real answer, from wherever: the guess is over, and the note is
    // brought up to date at once rather than ten minutes from now.
    setGuess(false);
    writeSystemClock(epoch);
    noteKnown();
    if (s_begun) { s_prefs.putUInt("last", epoch); s_lastNote = millis(); }
    if (s_onSet && isSet()) s_onSet(epoch);
    return true;
}

uint32_t uptimeSec() { return millis() / 1000u; }

void formatUptime(char* out, size_t n) {
    const uint32_t s = uptimeSec();
    const uint32_t d = s / 86400u;
    const uint32_t h = (s % 86400u) / 3600u;
    const uint32_t m = (s % 3600u) / 60u;
    const uint32_t sec = s % 60u;
    if (d) snprintf(out, n, "%lud %02lu:%02lu:%02lu",
                    (unsigned long)d, (unsigned long)h,
                    (unsigned long)m, (unsigned long)sec);
    else   snprintf(out, n, "%02lu:%02lu:%02lu",
                    (unsigned long)h, (unsigned long)m, (unsigned long)sec);
}

static bool localNow(struct tm& tmv, uint32_t epoch = 0) {
    if (!isSet()) return false;
    const time_t t = (time_t)(epoch ? epoch : nowEpoch());
    localtime_r(&t, &tmv);
    return true;
}

void formatClock(char* out, size_t n) {
    struct tm tmv;
    if (!localNow(tmv)) { snprintf(out, n, "not set"); return; }
    snprintf(out, n, "%04d-%02d-%02d %02d:%02d%s",
             tmv.tm_year + 1900, tmv.tm_mon + 1, tmv.tm_mday,
             tmv.tm_hour, tmv.tm_min, s_guess ? " at least" : "");
}

void formatStamp(uint32_t ms, char* out, size_t n) {
    if (trusted()) {
        // Wind the wall clock back by however long ago the stamp was
        // taken. The stamp itself is a millis() value, so the arithmetic
        // has to happen in uptime and only then convert.
        const uint32_t nowMs  = millis();
        const uint32_t agoSec = (nowMs > ms) ? (nowMs - ms) / 1000u : 0u;
        struct tm then, today;
        localNow(then, nowEpoch() - agoSec);
        localNow(today);
        if (then.tm_yday == today.tm_yday && then.tm_year == today.tm_year)
            snprintf(out, n, "%02d:%02d", then.tm_hour, then.tm_min);
        else
            // Another day: the date says more than the hour would.
            snprintf(out, n, "%d/%d", then.tm_mon + 1, then.tm_mday);
        return;
    }
    // Unchanged from before the clock existed: minutes and seconds since
    // boot. Not useful for telling the time, but it still orders events,
    // which is all it ever did.
    const uint32_t sec = ms / 1000u;
    snprintf(out, n, "%02lu:%02lu",
             (unsigned long)(sec / 60u), (unsigned long)(sec % 60u));
}

void formatEpochStamp(uint32_t epoch, char* out, size_t n) {
    if (!epoch) { snprintf(out, n, "--:--"); return; }
    // The zone is applied at boot whether or not the clock is set, so a
    // stamp from a boot that knew the time still reads right in one that
    // does not; it just cannot say "today".
    struct tm then, today;
    const time_t t = (time_t)epoch;
    localtime_r(&t, &then);
    if (localNow(today) && then.tm_yday == today.tm_yday && then.tm_year == today.tm_year)
        snprintf(out, n, "%02d:%02d", then.tm_hour, then.tm_min);
    else
        snprintf(out, n, "%d/%d", then.tm_mon + 1, then.tm_mday);
}

// ---- the calendar ------------------------------------------------------
uint8_t  hour()    { struct tm t; return localNow(t) ? (uint8_t)t.tm_hour : 0; }
uint8_t  minute()  { struct tm t; return localNow(t) ? (uint8_t)t.tm_min  : 0; }
uint8_t  weekday() { struct tm t; return localNow(t) ? (uint8_t)t.tm_wday : 0; }
bool     weekend() { const uint8_t d = weekday(); return trusted() && (d == 0 || d == 6); }
bool     night()   { const uint8_t h = hour(); return trusted() && (h >= 23 || h < 5); }

uint32_t localDay() {
    struct tm t;
    if (!localNow(t)) return 0;
    // Days since the epoch in LOCAL time: the UTC day number shifted by the
    // zone, so midnight here is where the count ticks.
    const time_t e = (time_t)nowEpoch();
    struct tm u; gmtime_r(&e, &u);
    int32_t day = (int32_t)(e / 86400);
    if (t.tm_yday != u.tm_yday || t.tm_year != u.tm_year) {
        // Local is on the other side of a UTC midnight, one way or the other.
        const bool ahead = (t.tm_year > u.tm_year) || (t.tm_year == u.tm_year && t.tm_yday > u.tm_yday);
        day += ahead ? 1 : -1;
    }
    return (uint32_t)day;
}

static const char* const DAY_NAMES[]   = { "SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT" };
static const char* const MONTH_NAMES[] = { "JAN", "FEB", "MAR", "APR", "MAY", "JUN",
                                           "JUL", "AUG", "SEP", "OCT", "NOV", "DEC" };

void formatDate(char* out, size_t n) {
    struct tm t;
    if (!localNow(t)) { snprintf(out, n, "NO DATE YET"); return; }
    snprintf(out, n, "%s %s %d", DAY_NAMES[t.tm_wday], MONTH_NAMES[t.tm_mon], t.tm_mday);
}

void formatTime(char* out, size_t n, bool twelveHour, bool* pm) {
    struct tm t;
    if (!localNow(t)) { snprintf(out, n, "--:--"); if (pm) *pm = false; return; }
    int h = t.tm_hour;
    if (pm) *pm = h >= 12;
    if (twelveHour) { h %= 12; if (h == 0) h = 12; }
    snprintf(out, n, twelveHour ? "%d:%02d" : "%02d:%02d", h, t.tm_min);
}

// ---- the zone ------------------------------------------------------------
// POSIX rules rather than fixed offsets so daylight saving takes care of
// itself. Names are what fits a settings row.
struct Zone { const char* name; const char* rule; };
static const Zone ZONES[] = {
    { "US EASTERN",  "EST5EDT,M3.2.0,M11.1.0" },
    { "US CENTRAL",  "CST6CDT,M3.2.0,M11.1.0" },
    { "US MOUNTAIN", "MST7MDT,M3.2.0,M11.1.0" },
    { "ARIZONA",     "MST7" },
    { "US PACIFIC",  "PST8PDT,M3.2.0,M11.1.0" },
    { "ALASKA",      "AKST9AKDT,M3.2.0,M11.1.0" },
    { "HAWAII",      "HST10" },
    { "ATLANTIC",    "AST4ADT,M3.2.0,M11.1.0" },
    { "NEWFOUNDLAND","NST3:30NDT,M3.2.0,M11.1.0" },
    { "BRAZIL",      "<-03>3" },
    { "UTC",         "UTC0" },
    { "UK",          "GMT0BST,M3.5.0/1,M10.5.0" },
    { "EU CENTRAL",  "CET-1CEST,M3.5.0,M10.5.0/3" },
    { "EU EASTERN",  "EET-2EEST,M3.5.0/3,M10.5.0/4" },
    { "MOSCOW",      "MSK-3" },
    { "INDIA",       "IST-5:30" },
    { "CHINA",       "CST-8" },
    { "JAPAN",       "JST-9" },
    { "AUS EASTERN", "AEST-10AEDT,M10.1.0,M4.1.0/3" },
    { "AUS WESTERN", "AWST-8" },
    { "NEW ZEALAND", "NZST-12NZDT,M9.5.0,M4.1.0/3" },
    // The rest came with issue #19. Appended, never inserted: a board keeps
    // its zone as an index in NVS, so a zone that moved would put every
    // board already set to it an hour or more out. ORDER below is where they show up.
    { "MEXICO",      "CST6" },                            // no daylight saving since 2022
    { "COLOMBIA",    "<-05>5" },                          // and Peru, Ecuador, Panama, Cancun
    { "CHILE",       "<-04>4<-03>,M9.1.6/24,M4.1.6/24" },
    { "ARGENTINA",   "<-03>3" },
    { "W AFRICA",    "WAT-1" },                           // Nigeria, Algeria, Tunisia: no summer time
    { "S AFRICA",    "SAST-2" },
    { "E AFRICA",    "EAT-3" },
    { "ISRAEL",      "IST-2IDT,M3.4.4/26,M10.5.0" },
    { "TURKEY",      "<+03>-3" },
    { "GULF",        "<+04>-4" },                         // Dubai, Oman, the Caucasus
    { "PAKISTAN",    "PKT-5" },
    { "BANGLADESH",  "<+06>-6" },
    { "SE ASIA",     "<+07>-7" },                         // Thailand, Vietnam, Jakarta
    { "SINGAPORE",   "<+08>-8" },                         // and Malaysia, the Philippines
    { "KOREA",       "KST-9" },
    { "QUEENSLAND",  "AEST-10" },                         // Brisbane: AUS EASTERN's hour, no summer time
    { "AUS CENTRAL", "ACST-9:30ACDT,M10.1.0,M4.1.0/3" },
    { "DARWIN",      "ACST-9:30" },
};
static const uint8_t ZONES_N = sizeof(ZONES) / sizeof(ZONES[0]);

// The order PREV/NEXT and the settings row walk them: west to east from the
// US, the way the list always started. Indexes into ZONES.
static const uint8_t ORDER[] = {
    0, 1, 2, 3, 4, 5, 6,                 // the US
    21, 22, 23, 7, 8, 9, 24,             // Mexico to Argentina
    10, 11, 25, 12, 26, 13, 28, 27,      // UTC, UK, Africa, Europe, Israel
    29, 14, 30, 31, 15, 32, 33,          // Turkey to SE Asia
    16, 34, 19, 35, 17,                  // China to Japan
    38, 37, 36, 18, 20,                  // Australia, New Zealand
};
static_assert(sizeof(ORDER) == ZONES_N, "every zone once in ORDER");

uint8_t     zoneCount()        { return ZONES_N; }
const char* zoneName(uint8_t i){ return ZONES[i < ZONES_N ? i : 0].name; }
uint8_t zoneStep(uint8_t i, int dir) {
    uint8_t at = 0;
    for (uint8_t k = 0; k < ZONES_N; k++) if (ORDER[k] == i) { at = k; break; }
    return ORDER[(at + ZONES_N + (dir < 0 ? -1 : 1)) % ZONES_N];
}
void applyZone(uint8_t i) {
    setenv("TZ", ZONES[i < ZONES_N ? i : 0].rule, 1);
    tzset();
}

// ---- network time ----------------------------------------------------------
// One NTP request, by hand, rather than LWIP's SNTP client. That client
// waits a random zero to five seconds before its first request (its
// SNTP_STARTUP_DELAY), which is longer than the whole boot check; measured
// as "no answer in 2500 ms" on the soak board. A single UDP packet gets
// an answer in the time a DNS lookup takes.
void syncStart() {}
void syncStop()  {}

#if defined(ARDUINO_ARCH_ESP32)
static bool ntpOnce(const char* host, uint32_t ms) {
    IPAddress ip;
    if (!WiFi.hostByName(host, ip)) return false;
    WiFiUDP udp;
    if (!udp.begin(2390)) return false;
    uint8_t pkt[48] = {0};
    pkt[0] = 0x1B;                       // LI 0, version 3, mode 3 (client)
    udp.beginPacket(ip, 123);
    udp.write(pkt, sizeof pkt);
    udp.endPacket();
    const uint32_t t0 = millis();
    bool got = false;
    while (millis() - t0 < ms) {
        if (udp.parsePacket() >= 48) {
            udp.read(pkt, sizeof pkt);
            // Transmit timestamp, seconds since 1900.
            const uint32_t secs1900 = ((uint32_t)pkt[40] << 24) | ((uint32_t)pkt[41] << 16) |
                                      ((uint32_t)pkt[42] << 8)  |  (uint32_t)pkt[43];
            const uint32_t epoch = secs1900 - 2208988800UL;
            got = setEpoch(epoch);
            break;
        }
        delay(10);
    }
    udp.stop();
    return got;
}
#endif

bool syncWait(uint32_t ms) {
#if defined(ARDUINO_ARCH_ESP32)
    const uint32_t t0 = millis();
    static const char* const HOSTS[] = { "pool.ntp.org", "time.google.com" };
    for (const char* h : HOSTS) {
        const uint32_t used = millis() - t0;
        if (used >= ms) break;
        if (ntpOnce(h, (ms - used) / 2 < 400 ? ms - used : (ms - used) / 2)) { s_synced = true; s_syncMs = millis(); if (!s_syncMs) s_syncMs = 1; break; }
    }
    if (isSet()) noteKnown();
    return isSet();
#else
    (void)ms;
    return isSet();
#endif
}

bool synced() { return s_synced; }
uint32_t lastSyncMs() { return s_syncMs; }

// ---- the board's own history ----------------------------------------------
uint32_t bornEpoch() { return s_born; }
uint32_t daysTogether() {
    const uint32_t now = nowEpoch();
    if (!s_born || !now || now < s_born) return 0;
    return (now - s_born) / 86400u;
}
uint32_t greetedDay()               { return s_greeted; }
void     setGreetedDay(uint32_t d)  { s_greeted = d; if (s_begun) s_prefs.putUInt("greet", d); }
uint32_t milestoneSaid()            { return s_mileSaid; }
void     setMilestoneSaid(uint32_t d){ s_mileSaid = d; if (s_begun) s_prefs.putUInt("mile", d); }

void begin() {
    if (s_begun) return;
    s_prefs.begin("clock", false);
    s_begun    = true;
    s_born     = s_prefs.getUInt("born", 0);
    s_greeted  = s_prefs.getUInt("greet", 0);
    s_mileSaid = s_prefs.getUInt("mile", 0);
    // Carried across a soft reset with the date already known: the first
    // such boot is still the first day.
    if (isSet()) {
#if defined(ARDUINO_ARCH_ESP32)
        if (s_guessWord == GUESS_MAGIC) {
            s_guess = true;
            Serial.println("[clock] still the note's guess from before the restart");
            return;
        }
#endif
        noteKnown();
        return;
    }
    // A cold boot: the note to self, if there is one, as a floor.
    const uint32_t last = s_prefs.getUInt("last", 0);
    if (last > kPlausible) {
        writeSystemClock(last);
        setGuess(true);
        char buf[40];
        formatClock(buf, sizeof buf);
        Serial.printf("[clock] no clock; starting from the last note: %s\n", buf);
    }
}

void tick(uint32_t now) {
    // The note: only a real time is worth writing, and not too often --
    // flash has a life, and ten minutes of doubt is nothing next to a
    // night with the power off.
    if (!s_begun || !trusted()) return;
    if (now - s_lastNote < NOTE_EVERY_MS) return;
    s_lastNote = now;
    s_prefs.putUInt("last", nowEpoch());
}

static bool (*s_consoleHook)(const char* line) = nullptr;
void setConsoleHook(bool (*hook)(const char* line)) { s_consoleHook = hook; }

void pollSerial() {
    // A line buffer rather than a parser. Anything that is not the one
    // command is answered and dropped -- this is a debug port, and silence
    // in response to a typo is worse than a line of help.
    // Long enough for an NVS SET line (a 256-byte value is 512 hex digits).
    static char line[600];
    static uint16_t len = 0;

    while (Serial.available() > 0) {
        const int c = Serial.read();
        if (c < 0) break;
        if (c == '\r') continue;
        if (c != '\n') {
            if (len < sizeof(line) - 1) line[len++] = (char)c;
            continue;   // keep reading; an over-long line is truncated, not split
        }
        line[len] = '\0';
        len = 0;
        if (line[0] == '\0') continue;
        // Locked means locked here too -- otherwise the lock screen is a door
        // with a USB cable propped against it.
        if (Security::locked()) {
            Serial.println("[security] locked -- unlock it on the screen first.");
            continue;
        }
        if (NvsBackup::handle(line)) continue;
        if (s_consoleHook && s_consoleHook(line)) continue;
        // The ignore list, for the web flasher: IGNORE LIST prints one
        // "IGN <mac> <type> <name>" line each and "IGN END <n>"; IGNORE ADD
        // <mac> [type] and IGNORE DEL <mac> change it. A MAC is twelve hex
        // digits, colons allowed.
        if (strncasecmp(line, "IGNORE ", 7) == 0) {
            const char* a = line + 7;
            if (strcasecmp(a, "LIST") == 0) {
                const uint8_t n = IgnoreList::count();
                for (uint8_t i = 0; i < n; i++) {
                    const uint8_t* m = IgnoreList::macAt(i);
                    const DetectionType t = IgnoreList::typeAt(i);
                    if (m) Serial.printf("IGN %02x%02x%02x%02x%02x%02x %u %s\n", m[0], m[1], m[2], m[3], m[4], m[5],
                                         (unsigned)t, detectionTypeName(t));
                }
                Serial.printf("IGN END %u\n", (unsigned)n);
                continue;
            }
            const bool add = strncasecmp(a, "ADD ", 4) == 0, del = strncasecmp(a, "DEL ", 4) == 0;
            if (add || del) {
                const char* p = a + 4;
                uint8_t mac[6];
                bool ok = true;
                for (int i = 0; i < 6 && ok; i++) {
                    while (*p == ':' || *p == '-' || *p == ' ') p++;
                    char hx[3] = { p[0], p[0] ? p[1] : '\0', '\0' };
                    char* end = nullptr;
                    const long v = strtol(hx, &end, 16);
                    ok = hx[0] && hx[1] && end == hx + 2;
                    mac[i] = (uint8_t)v;
                    p += 2;
                }
                if (!ok) { Serial.println("[ignore] bad: a MAC is twelve hex digits"); continue; }
                if (add) {
                    const int ty = atoi(p);
                    const DetectionType t = ty > 0 && ty < (int)DetectionType::COUNT ? (DetectionType)ty : DetectionType::UNKNOWN;
                    Serial.println(IgnoreList::add(mac, t) ? "[ignore] added" : "[ignore] not added: full, or already there");
                } else {
                    Serial.println(IgnoreList::remove(mac) ? "[ignore] removed" : "[ignore] not on the list");
                }
                continue;
            }
            Serial.println("[ignore] one of: IGNORE LIST, IGNORE ADD <mac> [type], IGNORE DEL <mac>");
            continue;
        }

        if (strncasecmp(line, "FLOOD ", 6) == 0) {
            // A thousand a second is five times the loudest room measured;
            // a typo like -1 would be sixty-five thousand in one burst.
            int n = atoi(line + 6);
            if (n < 0) n = 0;
            if (n > 1000) n = 1000;
            floodSet((uint16_t)n);
            continue;
        }
        if (strncasecmp(line, "SCAN ", 5) == 0) {
            const char* a = line + 5;
            while (*a == ' ') a++;
            if      (strcasecmp(a, "ACTIVE")  == 0) { setScanPin(1); Serial.println("[scan] pinned ACTIVE"); }
            else if (strcasecmp(a, "PASSIVE") == 0) { setScanPin(2); Serial.println("[scan] pinned PASSIVE"); }
            else if (strcasecmp(a, "AUTO")    == 0) { setScanPin(0); Serial.println("[scan] back to AUTO"); }
            else Serial.println("[scan] unknown. One of: ACTIVE, PASSIVE, AUTO");
            continue;
        }
        if (strncasecmp(line, "INTERVAL ", 9) == 0) {
            unsigned ms = 0, win = 0;
            if (sscanf(line + 9, "%u %u", &ms, &win) == 2) {
                setScanInterval((uint16_t)ms, (uint8_t)win);
                Serial.printf("[scan] interval %u ms, window %u ms from the next restart\n", ms, win);
            }
            continue;
        }
        if (strncasecmp(line, "WINDOW ", 7) == 0) {
            setScanWindow((uint8_t)atoi(line + 7));
            continue;
        }
        if (strcasecmp(line, "WIFI") == 0) {
            OtaWifi::printSaved();
            continue;
        }
#if defined(SENSE_CYD_APP)
        // HUMAN SENSING on the bench (upstream SquachWatch v1.42-v1.49):
        // SENSE OPEN / SENSE CLOSE / SENSE OPEN NOWIFI open or leave the screen,
        // SENSE NEXT / BACK turn its page, SENSE SLEEP / WAKE its screen, and
        // SENSE <cmd> goes to the engine (cal, rates, stat, ... SENSE HELP).
        // MuleSkin's SHOT (dev builds) stands in for upstream's SENSE SHOT.
        if (strcasecmp(line, "SENSE OPEN") == 0) { g_senseConsole = 1; continue; }
        if (strcasecmp(line, "SENSE OPEN NOWIFI") == 0) { g_senseConsole = 3; continue; }   // as if none were saved
        if (strcasecmp(line, "SENSE CLOSE") == 0) { g_senseConsole = 2; continue; }
        if (strcasecmp(line, "SENSE NEXT") == 0)  { g_senseConsole = 4; continue; }   // the next page (SCOPE...)
        if (strcasecmp(line, "SENSE BACK") == 0)  { g_senseConsole = 5; continue; }
        if (strcasecmp(line, "SENSE SLEEP") == 0) { g_senseConsole = 6; continue; }   // the SLEEP button
        if (strcasecmp(line, "SENSE WAKE") == 0)  { g_senseConsole = 7; continue; }
        if (strncasecmp(line, "SENSE ", 6) == 0) { ::senseCydCommand(line + 6); continue; }
#endif
        if (strcasecmp(line, "INVERT") == 0) { g_consoleInvert = true; continue; }
        if (strcasecmp(line, "ADC") == 0)    { g_consoleAdc = true; continue; }
        if (strcasecmp(line, "XYZZY") == 0)  { g_consoleXyzzy = true; continue; }
#if SQW_DEVTOOLS
        if (strcasecmp(line, "SHOT") == 0)       { g_devShot = true; continue; }
        if (strcasecmp(line, "IMU") == 0)        { static bool on = false; on = !on; Shake::setTrace(on);
                                                   Serial.printf("[imu] trace %s", on ? "on" : "off"); Serial.println(); continue; }
        if (strncasecmp(line, "TYPE ", 5) == 0) {
            g_devTypeN = 0;
            strncpy(g_devType, line + 5, sizeof g_devType - 1);
            g_devType[sizeof g_devType - 1] = 0;
            g_devTypeAt = 0; g_devTypeN = (uint8_t)strlen(g_devType);
            continue;
        }
        if (strcasecmp(line, "KEY NEXT") == 0)   { g_devKey = 1; continue; }
        if (strcasecmp(line, "KEY PREV") == 0)   { g_devKey = 2; continue; }
        if (strcasecmp(line, "KEY HOME") == 0)   { g_devKey = 3; continue; }
        if (strcasecmp(line, "KEY BACK") == 0)   { g_devKey = 5; continue; }
        if (strcasecmp(line, "KEY SELECT") == 0) { g_devKey = 6; continue; }
        if (strncasecmp(line, "KEY PRESS", 9) == 0) {
            g_devKeyMs = (uint16_t)atoi(line + 9);
            g_devKey = 4;
            continue;
        }
#endif
        if (strcasecmp(line, "LEGEND") == 0) { g_consoleLegend = true; continue; }
        if (strcasecmp(line, "SELFTEST") == 0) { g_consoleSelfTest = true; continue; }
        // PUSH ALERTS: the topic URL and the token are set here, the switch
        // and a test message in main.cpp. "PUSH URL -" clears.
        if (strncasecmp(line, "PUSH URL ", 9) == 0) {
            Settings::setPushUrl(line + 9);
            Serial.printf("[push] url %s\n", Settings::pushUrl()[0] ? Settings::pushUrl() : "cleared");
            continue;
        }
        if (strncasecmp(line, "PUSH NAME ", 10) == 0) {
            Settings::setPushName(line + 10);
            Serial.printf("[push] name %s\n", Settings::pushName()[0] ? Settings::pushName() : "(the Bluetooth name)");
            continue;
        }
        if (strncasecmp(line, "PUSH BTNTOKEN ", 14) == 0) {
            Settings::setPushBtnToken(line + 14);
            Serial.printf("[push] button token %s\n", Settings::pushBtnToken()[0] ? "set" : "cleared (the buttons carry the board's)");
            continue;
        }
        if (strncasecmp(line, "PUSH TOKEN ", 11) == 0) {
            Settings::setPushToken(line + 11);
            Serial.printf("[push] token %s\n", Settings::pushToken()[0] ? "set" : "cleared");
            continue;
        }
        if (strcasecmp(line, "UPDATE BT") == 0) { g_consoleBtUpdate = true; continue; }
        // PUSH OPTIONS, from the web flasher: which types CHOSEN pushes, and
        // PUSH AT NIGHT's own hours.
        if (strcasecmp(line, "WHO") == 0) { g_consoleWho = true; continue; }
        if (strcasecmp(line, "RING") == 0) { g_consoleRing = true; continue; }
#if defined(MEOWKIT)
        // MEOW: the MeowKit's expander and power chip, read back (bring-up).
        if (strcasecmp(line, "MEOW") == 0) { MeowKit::report(); continue; }
#endif
#if defined(SQW_TRACKBALL)
        if (strcasecmp(line, "TBALL") == 0) {
            g_ballTrace = !g_ballTrace;
            Serial.printf("[ball] trace %s, %u edges a step\n", g_ballTrace ? "on" : "off", (unsigned)g_ballEdgesPerStep);
            tdeckBallStatus();
            continue;
        }
        if (strncasecmp(line, "TBALL ", 6) == 0) {
            const int n = atoi(line + 6);
            if (n >= 1 && n <= 50) g_ballEdgesPerStep = (uint8_t)n;
            Serial.printf("[ball] %u edges a step\n", (unsigned)g_ballEdgesPerStep);
            tdeckBallStatus();
            continue;
        }
#endif
#if SQW_RING
        if (strncasecmp(line, "RING NAME ", 10) == 0) {
            TagRing::armFind(line + 10);
            Serial.printf("[ring] waiting for a device named *%s* that takes connections\n", line + 10);
            continue;
        }
#endif
        if (strcasecmp(line, "PUSH TYPES LIST") == 0) {
            const uint32_t m = Settings::pushTypes();
            for (uint8_t t = 1; t < (uint8_t)DetectionType::COUNT && t < 32; t++)
                Serial.printf("PT %u %s %u\n", (unsigned)t, detectionTypeName((DetectionType)t), (unsigned)((m >> t) & 1u));
            Serial.printf("PT END %u %u %u\n", (unsigned)Settings::pushWhat(),
                          (unsigned)Settings::pushQuietStart(), (unsigned)Settings::pushQuietEnd());
            continue;
        }
        if (strncasecmp(line, "PUSH TYPES ", 11) == 0) {
            const char* a = line + 11;
            const uint32_t m = (a[0] == '-') ? 0u : (uint32_t)strtoul(a, nullptr, 16) & ~1u;   // bit 0: UNKNOWN, never
            Settings::setPushTypes(m);
            if (m) Settings::setPushWhat(3);
            Serial.printf("[push] types %08lx, PUSH WHAT %u\n", (unsigned long)m, (unsigned)Settings::pushWhat());
            continue;
        }
        if (strncasecmp(line, "PUSH QUIET ", 11) == 0) {
            const char* a = line + 11;
            if (a[0] == '-') {
                Settings::setPushQuiet(255, 255);
            } else {
                char* end = nullptr;
                const unsigned s = (unsigned)strtoul(a, &end, 10);
                const unsigned e = (unsigned)strtoul(end, nullptr, 10);
                Settings::setPushQuiet((uint8_t)s, (uint8_t)e);
            }
            if (Settings::pushQuietStart() <= 23)
                Serial.printf("[push] quiet %u-%u\n", (unsigned)Settings::pushQuietStart(), (unsigned)Settings::pushQuietEnd());
            else
                Serial.println("[push] quiet: NIGHT DIM's hours");
            continue;
        }
        if (strcasecmp(line, "PUSH OFF") == 0)  { g_consolePush = 0; continue; }
        if (strcasecmp(line, "PUSH ON") == 0)   { g_consolePush = 1; continue; }
        if (strcasecmp(line, "PUSH TEST") == 0) { g_consolePush = 2; continue; }
        if (strcasecmp(line, "LIVE ON") == 0)  { g_liveOn = true;  Serial.println("[live] on: type,mac,rssi,channel,hits,again,vendor,name"); continue; }
        if (strcasecmp(line, "LIVE OFF") == 0) { g_liveOn = false; Serial.println("[live] off"); continue; }
        if (strcasecmp(line, "AURA") == 0)   { g_consoleAura = true; continue; }
        if (strncasecmp(line, "OUTFIT ", 7) == 0) { g_consoleOutfit = (int8_t)atoi(line + 7); g_consoleOutfitSet = true; continue; }
        if (strcasecmp(line, "PINS") == 0)   { g_consolePins = true; continue; }
        if (strcasecmp(line, "I2C") == 0)    { g_consoleI2c = true; continue; }
        if (strcasecmp(line, "WATCHTEST") == 0) { g_consoleWatchTest = true; continue; }
        if (strcasecmp(line, "ROT") == 0)    { g_consoleRotate = true; continue; }
        if (strcasecmp(line, "BATT") == 0)    { g_consoleBatt = true; continue; }
        if (strcasecmp(line, "BATTLOG") == 0) { g_consoleBattLog = true; continue; }
        if (strcasecmp(line, "RADIO TEST") == 0) { g_consoleRadioTest = !g_consoleRadioTest; Serial.printf("[radio] bench test %s\n", g_consoleRadioTest ? "ON: cycling on the cable, screen or not" : "OFF"); continue; }
        if (strcasecmp(line, "PMU") == 0)    { g_consolePmu = true; continue; }
        if (strcasecmp(line, "GPS") == 0)    { g_consoleGps = 1; continue; }
        if (strcasecmp(line, "GPS OFF") == 0) { g_consoleGps = 2; continue; }
        if (strcasecmp(line, "GPS STATUS") == 0) { g_consoleGps = 3; continue; }
        if (strncasecmp(line, "GPS FAKE ", 9) == 0) {
            // Decimal degrees, e.g. GPS FAKE 40.7128 -74.0060.
            const double la = atof(line + 9);
            const char* sp = strchr(line + 9, ' ');
            const double lo = sp ? atof(sp + 1) : 0;
            g_consoleFakeLat7 = (int32_t)(la * 10000000.0);
            g_consoleFakeLon7 = (int32_t)(lo * 10000000.0);
            g_consoleGps = 4;
            continue;
        }
        if (strcasecmp(line, "WARDRIVE ON") == 0)  { g_consoleGps = 5; continue; }
        if (strcasecmp(line, "WARDRIVE OFF") == 0) { g_consoleGps = 6; continue; }
        if (strcasecmp(line, "WIGLE") == 0)        { g_consoleGps = 7; continue; }
        if (strcasecmp(line, "WIGLE ALL") == 0)    { g_consoleGps = 8; continue; }
        if (strcasecmp(line, "WIGLE CLEAR") == 0)  { g_consoleGps = 9; continue; }
        // WIGLEKEY <WiGLE's "Encoded for use" value>: the key for the boards
        // that upload by themselves (wigle_up.h), from the web flasher. The
        // others say so, so the page can tell the person to upload from it.
        if (strncasecmp(line, "WIGLEKEY ", 9) == 0) {
#if SQW_WIGLE_UPLOAD
            snprintf((char*)g_consoleWigleKey, sizeof g_consoleWigleKey, "%s", line + 9);
            g_consoleGps = 10;
#else
            Serial.println("[wigle] no upload on this board: send its files from the web flasher");
#endif
            continue;
        }
        if (strcasecmp(line, "RTC") == 0)    { g_consoleRtc = true; continue; }
        if (strcasecmp(line, "BUZZ") == 0)   { g_consoleBuzz = true; continue; }
        if (strcasecmp(line, "MOTION") == 0) { g_consoleMotion = true; continue; }
        if (strcasecmp(line, "XTAL") == 0)   { g_consoleXtal = true; continue; }
        if (strcasecmp(line, "RADIO DUTY") == 0) {
            Settings::cycleRadioDuty();
            Serial.printf("[radio] duty -> %s\n", Settings::radioDutyName(Settings::radioDutyRaw()));
            continue;
        }
        if (Lora::console(line)) continue;
        if (strcasecmp(line, "RUNTIME") == 0) { g_consoleRuntime = true; continue; }
#if defined(ARDUINO_ARCH_ESP32) && !defined(TWATCH_S3)
        if (strcasecmp(line, "CHARGE") == 0) { g_consoleCharge = true; continue; }
#endif
#if defined(ARDUINO_ARCH_ESP32)   // the radios themselves: nothing to ask in the emulator
        if (strcasecmp(line, "RADIO HEAL") == 0) { g_consoleHeal = true; continue; }
#if !defined(SQW_NO_RADIO)
        if (strcasecmp(line, "RADIO FULLCAL") == 0) {
            // Throw away the radio's saved tuning and restart: the next boot
            // has nothing to load, so it calibrates from scratch.
            Serial.printf("[radio] erasing saved RF calibration: err %d; restarting\n", (int)esp_phy_erase_cal_data_in_nvs());
            delay(300);
            ESP.restart();
        }
#endif
        if (strncasecmp(line, "RADIO", 5) == 0) { radioReport(strcasestr(line, "SCAN") != nullptr); continue; }
#if SQW_WIFI_5G
        // BAND: which WiFi bands the sniffer sweeps. BAND 2 is 2.4 GHz only,
        // as on every other board; BAND BOTH adds the 5 GHz slice. Saved.
        if (strncasecmp(line, "BAND", 4) == 0) {
            const char* arg = line + 4;
            while (*arg == ' ') arg++;
            if (strcasecmp(arg, "2") == 0 || strcasecmp(arg, "2.4") == 0) { Settings::setWifi5(false); setWifi5Enabled(false); }
            else if (strcasecmp(arg, "BOTH") == 0 || strcasecmp(arg, "5") == 0) { Settings::setWifi5(true); setWifi5Enabled(true); }
            else if (*arg) { Serial.println("[radio] BAND 2 (2.4 GHz only) or BAND BOTH"); continue; }
            Serial.printf("[radio] band: %s\n", Settings::wifi5() ? "2.4 + 5 GHz" : "2.4 GHz only");
            continue;
        }
#endif
#endif
        if (strncasecmp(line, "ZONE ", 5) == 0) {
            // ZONE US EASTERN, or ZONE 4: the flasher sends the name it
            // worked out from the browser's own zone.
            const char* arg = line + 5;
            while (*arg == ' ') arg++;
            int found = -1;
            if (*arg >= '0' && *arg <= '9') {
                const long i = strtol(arg, nullptr, 10);
                if (i >= 0 && i < (long)zoneCount()) found = (int)i;
            } else {
                for (uint8_t i = 0; i < zoneCount(); i++)
                    if (strcasecmp(arg, zoneName(i)) == 0) { found = i; break; }
            }
            if (found >= 0) {
                Settings::setTimeZone((uint8_t)found);
                char buf[32];
                formatClock(buf, sizeof buf);
                Serial.printf("[zone] %s (%s)\n", zoneName((uint8_t)found), buf);
            } else {
                Serial.print("[zone] unknown. One of:");
                for (uint8_t i = 0; i < zoneCount(); i++) Serial.printf(" %s,", zoneName(i));
                Serial.println();
            }
        } else if (strncasecmp(line, "TIME ", 5) == 0) {
            const uint32_t e = (uint32_t)strtoul(line + 5, nullptr, 10);
            if (setEpoch(e)) {
                char buf[32];
                formatClock(buf, sizeof(buf));
                Serial.printf("[clock] set to %s\n", buf);
            } else {
                Serial.printf("[clock] refused %lu -- expected seconds since "
                              "the epoch, e.g. TIME %lu\n",
                              (unsigned long)e, (unsigned long)kPlausible + 1u);
            }
        } else if (strncasecmp(line, "PRIM", 4) == 0) {
            // Times every drawing primitive on the real frame buffer; see
            // runPrimBench() in main.cpp. Runs on the next pass of loop().
            g_benchPrimNow = true;
            Serial.println("[prim] on the next frame");
        } else if (strncasecmp(line, "BG ", 3) == 0) {
            // BG N: show background N until the next boot, without saving it.
            // For timing them one after another off the [frame] line.
            const long n = strtol(line + 3, nullptr, 10);
            if (n >= 0 && Settings::previewBackground((Settings::Background)n))
                Serial.printf("[bg] %ld %s\n", n, Settings::backgroundName((Settings::Background)n));
            else
                Serial.printf("[bg] no background %ld\n", n);
        } else if (strncasecmp(line, "BAND", 4) == 0) {
            // BAND ON/OFF: the 3.5in's per-pass row gate. Nothing anywhere
            // else -- the other boards draw one pass over a whole frame, and
            // the gate is not compiled into them at all.
            const char* arg = line + 4;
            while (*arg == ' ') arg++;
            if (strncasecmp(arg, "ON", 2) == 0)       DrawBand::setEnabled(true);
            else if (strncasecmp(arg, "OFF", 3) == 0) DrawBand::setEnabled(false);
            Serial.printf("[band] row gate %s\n", DrawBand::enabled() ? "on" : "off (whole screen, both passes)");
        } else if (strncasecmp(line, "TEMPO", 5) == 0) {
            // TEMPO P: every one of MuleSkin's durations at P percent, kept.
            const char* arg = line + 5;
            while (*arg == ' ') arg++;
            if (*arg >= '0' && *arg <= '9') {
                Settings::setMascotTempoPct((uint8_t)strtoul(arg, nullptr, 10));
                MuleSkin::setTempo(Settings::mascotTempoPct());
            }
            Serial.printf("[tempo] MuleSkin at %u%% -- a 2 s mood lasts %lu ms\n",
                          (unsigned)Settings::mascotTempoPct(), (unsigned long)(2000UL * Settings::mascotTempoPct() / 100));
        } else if (strncasecmp(line, "PACE", 4) == 0) {
            // PACE N: the mascot steps every N ms from now on (this boot).
            // PACE alone reports. For choosing the number by eye.
            const char* arg = line + 4;
            while (*arg == ' ') arg++;
            if (*arg >= '0' && *arg <= '9') uiMascotStepSet((uint32_t)strtoul(arg, nullptr, 10));
            Serial.printf("[pace] mascot steps every %lu ms (%lu a second)\n",
                          (unsigned long)uiMascotStepMs(), (unsigned long)(1000 / uiMascotStepMs()));
        } else if (strncasecmp(line, "FAST", 4) == 0) {
            // FAST ON / FAST OFF: the sprite's fast primitives, or the library's.
#if defined(ARDUINO_ARCH_ESP32)
            const char* arg = line + 4;
            while (*arg == ' ') arg++;
            if (strncasecmp(arg, "OFF", 3) == 0) FastSprite::setFast(false);
            else if (strncasecmp(arg, "ON", 2) == 0) FastSprite::setFast(true);
            Serial.printf("[fast] %s\n", FastSprite::fast() ? "on" : "off -- the library's primitives");
#else
            Serial.println("[fast] not on this build");
#endif
        } else if (strncasecmp(line, "PUSH", 4) == 0) {
            // PUSH / PUSH ON / PUSH OFF. The switch for the overlapped frame
            // push. Not behind BENCH_TOOLS on purpose: its whole job is to
            // rule the new path out on a board that is drawing strangely,
            // which will not be happening at a bench.
            const char* arg = line + 4;
            while (*arg == ' ') arg++;
            if (!FramePush::available()) {
                Serial.println("[push] not built for this board -- the ordinary push is the only one");
            } else if (strncasecmp(arg, "ON", 2) == 0) {
                FramePush::setEnabled(true);
                Serial.println("[push] overlapped push on");
            } else if (strncasecmp(arg, "OFF", 3) == 0) {
                FramePush::setEnabled(false);
                Serial.println("[push] off -- the ordinary push until the next boot");
            } else {
                Serial.printf("[push] %s. PUSH ON / PUSH OFF to change it\n",
                              FramePush::enabled() ? "on" : "off");
            }
        } else if (strncasecmp(line, "BLACKBOX", 8) == 0) {
            BlackBox::dump();
        } else if (strncasecmp(line, "LOG", 3) == 0) {
            logDump();
#if defined(ARDUINO_ARCH_ESP32)
        } else if (strncasecmp(line, "MEM", 3) == 0) {
            // Where the RAM actually is: the heap, the spare room at the
            // bottom of every task's stack, and how full the settings store
            // is. The stacks are fixed sizes picked years ago and never
            // measured; a store that fills up stops saving settings quietly.
            Serial.printf("[mem] heap %lu free, %lu largest\n",
                          (unsigned long)ESP.getFreeHeap(),
                          (unsigned long)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
            // uxTaskGetSystemState needs a trace facility this build does
            // not carry, so the tasks are asked for by name -- the ones with
            // a stack size somebody picked, which is the question here.
            static const char* TASKS[] = { "loopTask", "nimble_host", "btController",
                                           "wifi", "tiT", "esp_timer", "arduino_events",
                                           "sys_evt", "otawifi", "IDLE" };
            for (uint8_t i = 0; i < sizeof TASKS / sizeof TASKS[0]; i++) {
                TaskHandle_t th = xTaskGetHandle(TASKS[i]);
                if (!th) continue;
                Serial.printf("[mem] task %-16s spare %lu bytes\n", TASKS[i],
                              (unsigned long)uxTaskGetStackHighWaterMark(th));
            }
            nvs_stats_t ns;
            if (nvs_get_stats(nullptr, &ns) == ESP_OK)
                Serial.printf("[mem] settings store %u of %u entries used (%u free), %u namespaces\n",
                              (unsigned)ns.used_entries, (unsigned)ns.total_entries,
                              (unsigned)ns.free_entries, (unsigned)ns.namespace_count);
            else
                Serial.println("[mem] settings store: no stats");
#endif
#ifdef BENCH_TOOLS
        } else if (strncasecmp(line, "VERTEST ", 8) == 0) {
            Serial.printf("[ota] %s\n", OtaCore::testVersionDecision(line + 8));
        } else if (strncasecmp(line, "SIGTEST", 7) == 0) {
            Serial.printf("[ota] %s\n", OtaCore::testSignature());
        } else if (strncasecmp(line, "ARTBENCH", 8) == 0) {
            // How fast the Huffman-coded artwork decodes: every row of the
            // splash, timed. The yardstick for compressing anything that is
            // drawn every frame (the radar is ~34,000 pixels a frame).
            static uint8_t row[320];
            const uint32_t t0 = micros();
            for (int r = 0; r < 320; r++) MuleSkinArt::row(r, row);
            const uint32_t us = micros() - t0;
            Serial.printf("[bench] art: 320 rows of 320 px in %lu us, %lu ns a pixel\n",
                          (unsigned long)us, (unsigned long)(us * 1000ul / (320ul * 320ul)));
        } else if (strncasecmp(line, "ADVDUMP", 7) == 0) {
            // Print the raw advert of every tracker heard for N seconds
            // (default 60): the source of test/tracker_adverts.txt.
            const int s = atoi(line + 7);
            g_advDumpUntil = millis() + (uint32_t)(s > 0 ? s : 60) * 1000u;
            if (!g_advDumpUntil) g_advDumpUntil = 1;
            Serial.printf("[bench] dumping tracker adverts for %d s\n", s > 0 ? s : 60);
        } else if (strncasecmp(line, "DAYSFAKE ", 9) == 0) {
            // The away-days table, told a tracker was heard away from home on
            // the three days before today: the "near you on N days" alert
            // without the three days (it fires once the tag is heard again).
            uint8_t mac[6];
            unsigned v[6];
            if (sscanf(line + 9, "%x:%x:%x:%x:%x:%x", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5]) == 6 && Clock::isSet()) {
                for (int i = 0; i < 6; i++) mac[i] = (uint8_t)v[i];
                benchAwayDays(mac);
                Serial.printf("[bench] %s: seen on the 3 days before today\n", line + 9);
            } else {
                Serial.println("[bench] DAYSFAKE aa:bb:cc:dd:ee:ff (and the clock set)");
            }
        } else if (strncasecmp(line, "ALERTPUSH", 9) == 0) {
            // A made-up Flock alert through the real push path -- the
            // cooldown, the cap, the IGNORE button -- for the bench.
            g_benchAlertPush = true;
            Serial.println("[bench] a test alert for the push queue");
        } else if (strncasecmp(line, "UPDATE NOW", 10) == 0) {
            // A whole WiFi update, start to finish, with nobody at the board.
            // main.cpp picks this up on its next pass; see g_benchUpdateNow.
            g_benchUpdateNow = true;
            Serial.println("[bench] asking for a WiFi update");
        } else if (strncasecmp(line, "UPDATE STOP", 11) == 0) {
            g_benchUpdateStop = true;
            Serial.println("[bench] cancelling the update");
        } else if (strncasecmp(line, "CRASH ME", 8) == 0) {
            // Bench builds only (-DBENCH_TOOLS=1): a deliberate panic, to
            // prove the crash history catches one.
            Serial.println("[bench] crashing on purpose");
            serialFlush();
            volatile int* p = nullptr;
            *p = 1;
#endif
        } else {
            Serial.printf("[clock] unknown command. TIME <epoch seconds> sets the clock, "
                          "ZONE <name> the zone.\n");
        }
    }
}

}  // namespace Clock
