// MuleSkin-CYD — persisted user settings implementation
#include "settings.h"
#include "night_mode.h"
#include <string.h>
#include "clock.h"
#include "theme.h"
#include <Preferences.h>

namespace Settings {

static Preferences s_prefs;
static uint8_t     s_palette    = 0;
static Background  s_background = Background::RADAR;
static uint16_t    s_mascotPace   = 120;   // PACE: ms between the mascot's steps
static uint8_t     s_mascotTempo  = 70;    // TEMPO: percent on his durations
static bool        s_inverted   = false;
static bool        s_rgbSwapped = false;
static bool        s_colorChecked = false;
#if defined(TAB5)
static bool        s_tab5Flip = false, s_tab5Checked = false;
#endif
static bool        s_infoPrimerShown = false;
static bool        s_pocketNoteShown = false;
// Locked on the watch: a square screen with a crown has one way up, and a
// corner button that spins it is a thing to hit by accident on a wrist.
// Locked on the CrowPanel too, for a different reason: an RGB panel has no
// MADCTL, so rotating it would be a per-pixel software transform of an
// 800x480 buffer every frame -- and the panel is natively landscape anyway.
// And on the T-Deck: a keyboard under the screen has exactly one way up.
// And on the Tab5 for now: the blit turns the frame landscape and has no
// portrait mapping yet (tab5_board.h).
// And on the MeowKit: a joystick on one side and A/B on the other, held
// landscape (upstream v1.51.1).
#if defined(TWATCH_S3) || defined(CROWPANEL7) || defined(TDECK_PLUS) || defined(SQW_SMALL) || defined(TAB5) || defined(MEOWKIT)
static const bool DEFAULT_ROTATION_LOCK = true;
#else
static const bool DEFAULT_ROTATION_LOCK = false;
#endif
static bool        s_rotationLocked = DEFAULT_ROTATION_LOCK;
static bool        s_aura = true;
// The screen's starting rotation: landscape on every CYD; the watch reads
// one step round from that with its crown on the right (LilyGo's default).
#if defined(TWATCH_S3)
static const uint8_t DEFAULT_ROTATION = 2;
#elif defined(MEOWKIT)
// Landscape with the joystick on the left is rotation 3 on this panel (the
// maker's own firmware runs it there; upstream v1.51.1).
static const uint8_t DEFAULT_ROTATION = 3;
#elif defined(CROWPANEL7) || defined(TAB5)
static const uint8_t DEFAULT_ROTATION = 0;   // the panel is landscape as wired (the Tab5: as blitted)
#else
static const uint8_t DEFAULT_ROTATION = 1;
#endif
static uint8_t     s_rotation = DEFAULT_ROTATION;
// OFF / 5 / 10. Stored as the number itself rather than an index, so the
// value in NVS still means something if the choices ever change.
static uint8_t s_autoQuiet = 0;
static bool        s_backgroundLocked = false;
// Bit N = DetectionType N enabled. UNKNOWN (0) is never included -- see
// Types that arrive switched OFF, on a fresh install and on upgrade alike.
//
// Only IBEACON so far, and it is not a judgement about how interesting they
// are -- it is about how MANY. Proximity beacons are bolted to shelves in
// their dozens; one shop can put more of them in range than this device
// would otherwise see all week, and the ALERT screen is gated on confidence
// rather than on type, so with an exact-match signature every one of them
// would take over the display. Off by default, one tap away in DETECTION
// FILTER, and everything about the detection itself is honest either way.
//
// LISTENER joined it (upstream v1.50.0): a smart speaker on a kitchen counter
// is not something to be alerted about at home, only when it is somewhere it
// should not be, and the owner who wants the room check turns it on.
static const uint32_t DEFAULT_OFF = (1u << (uint8_t)DetectionType::IBEACON) |
                                    (1u << (uint8_t)DetectionType::LISTENER);

// typeEnabled()'s comment. Default has bits 1..(COUNT-1) set (every real
// type on), computed once at namespace-init time rather than a hand-
// maintained literal so it can never drift out of sync with COUNT.
// 32-bit, not 16. DetectionType::COUNT reached 17 when IBEACON was added
// (18 with HACKER, 19 with LORAWAN, 21 with MINE and MOTION),
// and bit 16 does not exist in a uint16_t -- the shift is undefined and the
// last type silently loses its switch. NVS has always stored this through
// putUInt/getUInt, so the saved format is unchanged and nothing migrates.
static uint32_t    s_typeMask = 0;
// MEDIUM (85%). Only ever consulted on a board that has never been told
// otherwise -- anyone who has touched the SIZE row has a stored value and
// keeps it, which is why changing this default is safe.
static uint8_t     s_sqSizeIx = 1;
static uint8_t     s_brightness = 255;
static Confidence  s_minConf    = Confidence::LOW_CONF;
static bool        s_boringMode = false;

// ---- power saver ---------------------------------------------------------
// Indices into the tables below rather than raw values, so the menu can
// cycle them without knowing what the steps are and a saved index stays
// valid if a step is ever inserted.
static const uint16_t SCREEN_TIMEOUTS[] = { 0, 15, 30, 60, 120, 300 };
static const uint8_t  SCREEN_TIMEOUTS_N = sizeof(SCREEN_TIMEOUTS) / sizeof(SCREEN_TIMEOUTS[0]);
static const uint8_t  IDLE_FPS[]        = { 0, 20, 12, 8, 5 };
static const uint8_t  IDLE_FPS_N        = sizeof(IDLE_FPS) / sizeof(IDLE_FPS[0]);
static const uint16_t IDLE_AFTER[]      = { 5, 10, 20, 30, 60 };
static const uint8_t  IDLE_AFTER_N      = sizeof(IDLE_AFTER) / sizeof(IDLE_AFTER[0]);
static const uint16_t CPU_MHZ[]         = { 240, 160, 80 };
static const uint8_t  CPU_MHZ_N         = sizeof(CPU_MHZ) / sizeof(CPU_MHZ[0]);

// On by default on the watch: a screen timeout is what makes a watch a
// watch, and the rest of the saver's rows stay at their stock values until
// someone changes them.
#if defined(TWATCH_S3)
static const bool DEFAULT_POWER_SAVER = true;
#elif defined(STICKS3)
// The StickS3 is a keychain on a small cell: a screen and a scan left on
// all day is not a fob. On by default, with a minute before the screen goes
// dark; any button, or a wiggle of the case, brings it back (see shake.cpp).
// (Upstream SquachWatch v1.42.)
static const bool DEFAULT_POWER_SAVER = true;
#else
static const bool DEFAULT_POWER_SAVER = false;
#endif
#if defined(STICKS3)
static const uint8_t DEFAULT_SCR_TIMEOUT_IX = 3;   // 60 s
static const uint8_t DEFAULT_DIM_LEVEL      = 0;   // dark: the backlight is the fob's biggest draw
#else
static const uint8_t DEFAULT_SCR_TIMEOUT_IX = 2;   // 30 s
static const uint8_t DEFAULT_DIM_LEVEL      = 16;  // ~6%, dim but not off
#endif
static bool     s_powerSaver   = DEFAULT_POWER_SAVER;
#if SQW_WIFI_5G
static bool     s_wifi5        = true;
#endif
static uint8_t  s_scrTimeoutIx = DEFAULT_SCR_TIMEOUT_IX;
static uint8_t  s_dimLevel     = DEFAULT_DIM_LEVEL;
static uint8_t  s_idleFpsIx    = 2;    // 12 fps
static uint8_t  s_idleAfterIx  = 1;    // 10 s
static uint8_t  s_cpuIx        = 0;    // 240 MHz, the stock clock
static const uint8_t  BLE_LISTEN[]   = { 25, 50, 75 };
static const uint16_t IDLE_CPU[]     = { 80, 160, 240 };
#if defined(TWATCH_S3)
static const uint8_t  BLE_LISTEN_DEFAULT = 0;   // 25%
static const uint8_t  IDLE_CPU_DEFAULT   = 0;   // 80 MHz asleep
#else
static const uint8_t  BLE_LISTEN_DEFAULT = 2;   // 75%, as always
static const uint8_t  IDLE_CPU_DEFAULT   = 2;   // no change asleep
#endif
static uint8_t  s_bleIx        = BLE_LISTEN_DEFAULT;
static uint8_t  s_idleCpuIx    = IDLE_CPU_DEFAULT;
static bool     s_wakeOnAlert  = true;
static bool     s_quietTrack   = true;
static bool     s_privacy      = false;
static bool     s_sensing      = false;
static uint8_t  s_senseArm     = 0;   // SenseMotion::Arm
static uint8_t  s_sensePage    = 0;
struct __attribute__((packed)) RunEntry { uint16_t boot, minutes; };
static const uint8_t RUNS_N = 8;
static RunEntry  s_runs[RUNS_N] = {};
static bool     s_watchPlus    = false;
static uint8_t  s_buzzMode     = 2;    // 0 OFF, 1 HIGH, 2 MED, 3 LOW; MED by default
// The watch's radio duty cycle: on for a few seconds, resting for the rest.
// 0 ALWAYS, 1 five seconds of thirty, 2 ten of sixty, 3 BLE always on with
// WiFi five of thirty. Watch only; the CYDs never read it.
static const char* const RADIO_DUTY_NAMES[] = { "ALWAYS", "5/30", "10/60", "BLE+5/30" };
static const uint8_t     RADIO_DUTY_N       = 4;
#if defined(TWATCH_S3)
// BLE+5/30: Bluetooth listens all the time, WiFi rests 25 s in every 30.
// Trackers walking past are the catches that cannot wait; WiFi is the
// radio that costs the most to keep on.
static const uint8_t RADIO_DUTY_DEFAULT = 3;
#else
static const uint8_t RADIO_DUTY_DEFAULT = 1;
#endif
static uint8_t  s_radioDutyIx  = RADIO_DUTY_DEFAULT;

// ---- buzzer --------------------------------------------------------------
// Opt in. The one setting here that can make a sound, so it starts off and
// stays off until somebody finds the row. Only the CrowPanel 7 shows it.
static bool     s_buzzer       = false;

// ---- LoRa -----------------------------------------------------------------
// SURVEY by default: the detector posture, everything in the band. FOCUS is
// the sysop's, set from the LORA screen or the console.
static uint8_t  s_loraMode     = 2;
static uint8_t  s_loraFocus    = 0;
static uint8_t  s_loraRegion   = 0;   // AUTO
static uint8_t  s_loraListen   = 3;   // BOTH
// The online lookups, all four OFF. See Settings::loraLookups() for why the
// default is the opposite of the update check's.
static bool     s_loraLookups  = false;
static bool     s_loraLkCall   = false;
static bool     s_loraLkOgn    = false;
static bool     s_loraLkFeed   = false;

// ---- status light --------------------------------------------------------
static bool    s_lightOn     = true;
static bool    s_lightAlerts = true;
static uint8_t s_lightIdle   = 1;    // BREATHE
static uint8_t s_lightColor  = 0;    // THEME
static uint8_t s_lightBright = 4;    // of 7
static bool    s_updateCheck  = true;
static bool    s_autoTime     = true;
static uint8_t s_nightMode    = 0;
static uint8_t s_nightPower   = 0;
static bool    s_labChannel   = false;
static uint8_t s_autoUpdate   = 0;     // 0 OFF, 1 AFTER 3 DAYS, 2 EARLY
static bool    s_pushOn       = false;
static char    s_pushUrl[100] = "";
static char    s_pushTok[48]  = "";
static char    s_pushBtnTok[48] = "";
static char    s_pushName[16] = "";
static uint8_t s_pushWhat     = 1;
static uint32_t s_pushTypes   = 0;
static uint8_t s_pushQS = 255, s_pushQE = 255;
static bool    s_pushNight    = true;
static uint8_t s_pushHome     = 0;
static bool    s_pushDaily    = true;
static uint8_t s_timeZone     = 10;   // UTC in Clock's table
static bool    s_tzChosen     = false;
static const char* const LIGHT_IDLE_NAMES[]  = { "OFF", "BREATHE", "SOLID" };
static const char* const BANTER_NAMES[]      = { "IMPORTANT", "LESS", "NORMAL", "MORE" };
static const float       BANTER_SCALE[]      = { 2.5f, 2.5f, 1.0f, 0.5f };
static uint8_t s_banter = 2;   // NORMAL: what every board did before the row existed
// BACKGROUND is stored as 10, after the fixed colours, so the indices saved
// by the first build stay what they were; the cycle below still visits it
// second, next to THEME, which is where it belongs on the screen.
static const char* const LIGHT_COLOR_NAMES[] = { "THEME", "RED", "ORANGE", "YELLOW", "GREEN",
                                                 "CYAN", "BLUE", "PURPLE", "PINK", "WHITE",
                                                 "BACKGROUND" };
static const uint8_t LIGHT_COLOR_N = sizeof(LIGHT_COLOR_NAMES) / sizeof(LIGHT_COLOR_NAMES[0]);

const char* backgroundName(Background b) {
    switch (b) {
        case Background::DIGITAL:    return "DIGITAL RAIN";
        case Background::STARFIELD: return "STARFIELD";
        case Background::TOASTERS:  return "FLYING TOASTERS";
        case Background::AQUARIUM:  return "AQUARIUM";
        case Background::TERMINAL:  return "TERMINAL LOG";
        case Background::FIREFLIES: return "FIREFLIES";
        case Background::FIRE:      return "FIRE";
        case Background::SNOWFALL:  return "SNOWFALL";
        case Background::SPECTRUM:  return "THE GIBSON";
        case Background::TUNNEL:    return "WIREFRAME TUNNEL";
        case Background::SYNTHWAVE: return "SYNTHWAVE";
        case Background::BLACK:     return "BLACK";
        case Background::MULESKIN:  return "MULESKIN";
        case Background::RADAR:     return "RADAR";
        default:                    return "?";
    }
}

// Every getter reports the STOCK value when the master switch is off, so
// the rest of the firmware never has to ask twice: one call tells it both
// whether the feature is on and what to do.
bool     powerSaver()       { return s_powerSaver; }
#if defined(TWATCH_S3)
// On the watch the screen times out POWER SAVER or not: a screen left on is
// never what a wrist wants. The two exceptions are the cable (main.cpp
// keeps it lit on USB) and NEVER, kept as the deliberate override.
uint16_t screenTimeoutSec() { return SCREEN_TIMEOUTS[s_scrTimeoutIx]; }
#else
uint16_t screenTimeoutSec() { return s_powerSaver ? SCREEN_TIMEOUTS[s_scrTimeoutIx] : 0; }
#endif
uint8_t  dimLevel()         { return s_dimLevel; }
uint8_t  idleFps()          { return s_powerSaver ? IDLE_FPS[s_idleFpsIx] : 0; }
uint16_t idleAfterSec()     { return IDLE_AFTER[s_idleAfterIx]; }
uint16_t cpuMhz()           { return s_powerSaver ? CPU_MHZ[s_cpuIx] : 240; }
bool     wakeOnAlert()      { return s_wakeOnAlert; }
bool     quietTrackers()    { return s_quietTrack; }
bool     privacyMode()      { return s_privacy; }
bool     sensing()          { return s_sensing; }
uint8_t  sensePage()        { return s_sensePage; }
bool     watchPlus()        { return s_watchPlus; }
bool     buzz()             { return s_buzzMode != 0; }
// Only while POWER SAVER is on. Either RADIO DUTY row (the Power screen,
// or WATCH in settings) picks the mode; neither turns the saver on.
uint8_t  radioDuty()        { return s_powerSaver ? s_radioDutyIx : 0; }
uint8_t  radioDutyRaw()     { return s_radioDutyIx; }
const char* radioDutyName(uint8_t ix) { return RADIO_DUTY_NAMES[ix < RADIO_DUTY_N ? ix : 0]; }
void cycleRadioDuty() {
    s_radioDutyIx = (uint8_t)((s_radioDutyIx + 1) % RADIO_DUTY_N);
    s_prefs.putUChar("pwrRadio", s_radioDutyIx);
}

uint16_t screenTimeoutSecRaw() { return SCREEN_TIMEOUTS[s_scrTimeoutIx]; }
uint8_t  idleFpsRaw()          { return IDLE_FPS[s_idleFpsIx]; }
uint16_t cpuMhzRaw()           { return CPU_MHZ[s_cpuIx]; }
uint8_t  bleListen()           { return s_powerSaver ? BLE_LISTEN[s_bleIx] : 75; }
uint8_t  bleListenRaw()        { return BLE_LISTEN[s_bleIx]; }
void cycleBleListen() {
    s_bleIx = (uint8_t)((s_bleIx + 1) % 3);
    s_prefs.putUChar("bleWin", s_bleIx);
}
uint16_t idleCpuMhz()          { return s_powerSaver ? IDLE_CPU[s_idleCpuIx] : 240; }
uint16_t idleCpuMhzRaw()       { return IDLE_CPU[s_idleCpuIx]; }
void cycleIdleCpu() {
    s_idleCpuIx = (uint8_t)((s_idleCpuIx + 1) % 3);
    s_prefs.putUChar("idleCpu", s_idleCpuIx);
}

#if SQW_WIFI_5G
bool wifi5()           { return s_wifi5; }
void setWifi5(bool on) { s_wifi5 = on; s_prefs.putBool("wifi5", on); }
#endif
void togglePowerSaver() {
    s_powerSaver = !s_powerSaver;
    s_prefs.putBool("pwrOn", s_powerSaver);
}
void cycleScreenTimeout() {
    s_scrTimeoutIx = (uint8_t)((s_scrTimeoutIx + 1) % SCREEN_TIMEOUTS_N);
    s_prefs.putUChar("pwrScrnT", s_scrTimeoutIx);
}
void adjustDimLevel(int8_t delta) {
    int v = (int)s_dimLevel + delta;
    if (v < 0)   v = 0;
    if (v > 128) v = 128;          // past half brightness it is not dim any more
    s_dimLevel = (uint8_t)v;
    s_prefs.putUChar("pwrDim", s_dimLevel);
}
void cycleIdleFps() {
    s_idleFpsIx = (uint8_t)((s_idleFpsIx + 1) % IDLE_FPS_N);
    s_prefs.putUChar("pwrFps", s_idleFpsIx);
}
void cycleIdleAfter() {
    s_idleAfterIx = (uint8_t)((s_idleAfterIx + 1) % IDLE_AFTER_N);
    s_prefs.putUChar("pwrIdleT", s_idleAfterIx);
}
void cycleCpuMhz() {
    s_cpuIx = (uint8_t)((s_cpuIx + 1) % CPU_MHZ_N);
    s_prefs.putUChar("pwrCpu", s_cpuIx);
}

uint8_t buzzStrength() { return s_buzzMode == 0 ? 0 : (uint8_t)(3 - s_buzzMode); }
const char* buzzModeName() {
    static const char* const N[] = { "OFF", "HIGH", "MED", "LOW" };
    return N[s_buzzMode < 4 ? s_buzzMode : 2];
}
void cycleBuzz() {
    s_buzzMode = (uint8_t)((s_buzzMode + 1) % 4);
    s_prefs.putUChar("buzzMode", s_buzzMode);
}
void noteRunMinutes(uint16_t boot, uint16_t minutes) {
    if (s_runs[0].boot == boot) {
        if (s_runs[0].minutes == minutes) return;
    } else {
        memmove(&s_runs[1], &s_runs[0], sizeof(RunEntry) * (RUNS_N - 1));
        s_runs[0].boot = boot;
    }
    s_runs[0].minutes = minutes;
    s_prefs.putBytes("runs", s_runs, sizeof s_runs);
}
uint8_t runHistory(uint16_t* boots, uint16_t* minutes, uint8_t cap) {
    uint8_t n = 0;
    for (uint8_t i = 0; i < RUNS_N && n < cap; i++) {
        if (!s_runs[i].boot) break;
        boots[n] = s_runs[i].boot; minutes[n] = s_runs[i].minutes; n++;
    }
    return n;
}
void togglePrivacyMode() {
    s_privacy = !s_privacy;
    s_prefs.putBool("privacy", s_privacy);
}
// HUMAN SENSING (upstream SquachWatch v1.42/v1.49): open or not, and its page.
void setSensing(bool on) {
    s_sensing = on;
    s_prefs.putBool("sensing", s_sensing);
}
uint8_t senseArm() { return s_senseArm; }
void cycleSenseArm() {
    s_senseArm = (uint8_t)((s_senseArm + 1) % 3);   // OFF, AT NIGHT, ALWAYS
    s_prefs.putUChar("senseArm", s_senseArm);
}
void setSensePage(uint8_t p) {
    if (p == s_sensePage) return;
    s_sensePage = p;
    s_prefs.putUChar("sensePg", p);
}
void toggleQuietTrackers() {
    s_quietTrack = !s_quietTrack;
    s_prefs.putBool("qTrack", s_quietTrack);
}
void setWatchPlus() {
    if (s_watchPlus) return;
    s_watchPlus = true;
    s_prefs.putBool("wPlus", true);
}
void toggleWakeOnAlert() {
    s_wakeOnAlert = !s_wakeOnAlert;
    s_prefs.putBool("pwrWake", s_wakeOnAlert);
}
bool buzzerOn()     { return s_buzzer; }
void toggleBuzzer() { s_buzzer = !s_buzzer; s_prefs.putBool("buzzer", s_buzzer); }
uint8_t loraMode()  { return s_loraMode; }
void cycleLoraMode() { s_loraMode = (uint8_t)((s_loraMode + 1) % 3); s_prefs.putUChar("loraMode", s_loraMode); }
uint8_t loraListen() { return s_loraListen; }
// BOTH, MESHTASTIC, MESHCORE, LORAWAN, OFF, and round. LORAWAN parks the
// radio on the band plan's downlink profile, where the LORAWAN detection
// (lora_opalert.h) is fed from; the meshes are not heard while it is there.
void cycleLoraListen() {
    static const uint8_t NEXT[5] = { 3, 2, 4, 1, 0 };
    s_loraListen = NEXT[s_loraListen <= 4 ? s_loraListen : 3];
    s_prefs.putUChar("loraLstn", s_loraListen);
}
const char* loraListenName() {
    static const char* const N[5] = { "OFF", "MESHTASTIC", "MESHCORE", "BOTH", "LORAWAN" };
    return N[s_loraListen <= 4 ? s_loraListen : 3];
}
uint8_t loraRegion() { return s_loraRegion; }
void setLoraRegion(uint8_t r) { s_loraRegion = r > 3 ? 0 : r; s_prefs.putUChar("loraRgn", s_loraRegion); }   // 0 AUTO, 1 EU, 2 US, 3 AU
uint8_t loraFocus() { return s_loraFocus; }
void setLoraFocus(uint8_t ix) { s_loraFocus = ix; s_prefs.putUChar("loraFocus", ix); }
// Keys: 8, 9, 9 and 9 characters, inside NVS's limit of 15, and none of them is
// a prefix of "loraChans" -- which matters, because that entry holds the whole
// channel list and is the one thing in this namespace that must not be
// shadowed by a near-miss key.
bool loraLookups()       { return s_loraLookups; }
void toggleLoraLookups() { s_loraLookups = !s_loraLookups; s_prefs.putBool("loraLkup", s_loraLookups); }
bool loraLookupCall()       { return s_loraLkCall; }
void toggleLoraLookupCall() { s_loraLkCall = !s_loraLkCall; s_prefs.putBool("loraLkCal", s_loraLkCall); }
bool loraLookupOgn()       { return s_loraLkOgn; }
void toggleLoraLookupOgn() { s_loraLkOgn = !s_loraLkOgn; s_prefs.putBool("loraLkOgn", s_loraLkOgn); }
bool loraLookupFeed()       { return s_loraLkFeed; }
void toggleLoraLookupFeed() { s_loraLkFeed = !s_loraLkFeed; s_prefs.putBool("loraLkMcF", s_loraLkFeed); }

// The channel list. Bytes in, bytes out: the store does not know or care what
// a MeshCore hashtag is, which is why this pair takes a blob and the record
// format lives with the decoders that write it.
size_t loraChannels(uint8_t* out, size_t cap) {
    if (!out || !cap) return 0;
    // getBytesLength on a missing key is 0, which is exactly the empty list --
    // no separate "has this ever been written" flag needed.
    size_t len = s_prefs.getBytesLength("loraChans");
    if (!len) return 0;
    if (len > cap) len = cap;
    return s_prefs.getBytes("loraChans", out, len);
}

bool setLoraChannels(const uint8_t* rec, size_t n) {
    // Preferences::putBytes returns early on a zero-length value without
    // touching NVS, so writing an empty list would be a silent no-op and the
    // old blob would survive to be restored at the next boot. That exact bug
    // shipped in v1.5.6 through v1.5.19 in IgnoreList::save(); emptying the list has
    // to remove the key instead.
    if (!rec || !n) { s_prefs.remove("loraChans"); return true; }
    return s_prefs.putBytes("loraChans", rec, n) == n;
}

// ---- easter-egg hunt progress ----------------------------------------
// Packed into one NVS entry rather than one each: the store has a few
// hundred entries free and this is not where they should go.
static uint32_t s_hunt = 0;

uint8_t huntProgress(Hunt h) {
    const uint8_t i = (uint8_t)h;
    if (i >= (uint8_t)Hunt::COUNT) return 0;
    return (uint8_t)((s_hunt >> (8 * i)) & 0xFFu);
}

void setHuntProgress(Hunt h, uint8_t v) {
    const uint8_t i = (uint8_t)h;
    if (i >= (uint8_t)Hunt::COUNT) return;
    const uint32_t next = (s_hunt & ~(0xFFu << (8 * i))) | ((uint32_t)v << (8 * i));
    if (next == s_hunt) return;            // nothing changed, nothing written
    s_hunt = next;
    s_prefs.putUInt("hunt", s_hunt);
}

void load() {
    s_prefs.begin("settings", false);
    s_hunt       = s_prefs.getUInt("hunt", 0);
    s_palette    = (uint8_t)s_prefs.getUChar("pal", 0);
    if (s_palette >= Theme::PALETTE_COUNT) s_palette = 0;
    // SYNTHWAVE is the default a fresh device comes up on -- it is the
    // scene the boot splash already uses, so first power-on flows from
    // the splash into the same sunset instead of switching to something
    // else the moment onboarding ends. Only affects installs with no
    // saved value; anyone who has ever picked a background keeps theirs.
    s_background = (Background)s_prefs.getUChar("bg", (uint8_t)Background::RADAR);
    if ((uint8_t)s_background >= BACKGROUND_COUNT) s_background = Background::RADAR;
    s_inverted   = s_prefs.getBool("inv", false);
    s_rgbSwapped = s_prefs.getBool("rgbswap", false);
    s_colorChecked = s_prefs.getBool("colorchk", false);
#if defined(TAB5)
    s_tab5Flip    = s_prefs.getBool("t5flip", false);
    s_tab5Checked = s_prefs.getBool("t5chk", false);
#endif
    // 120 and 70: chosen by eye on two boards the day the frame rate doubled
    // (2026-09-20), against 62 and 100, and kept.
    s_mascotPace   = (uint16_t)s_prefs.getUInt("pace", 120);
    s_mascotTempo  = s_prefs.getUChar("tempo", 70);
    if (s_mascotPace < 10 || s_mascotPace > 500) s_mascotPace = 120;
    if (s_mascotTempo < 50 || s_mascotTempo > 200) s_mascotTempo = 70;
    s_infoPrimerShown = s_prefs.getBool("infoprimer", false);
    s_pocketNoteShown = s_prefs.getBool("pocketnote", false);
    s_rotationLocked = s_prefs.getBool("rotlock", DEFAULT_ROTATION_LOCK);
    // A new key, not the top hat's: somebody who took the hat off never said
    // anything about the aura, and should see it once before deciding.
    s_aura           = s_prefs.getBool("aura", true);
    s_rotation = s_prefs.getUChar("rot", DEFAULT_ROTATION);
    if (s_rotation > 3) s_rotation = DEFAULT_ROTATION;
#if defined(TDECK_PLUS) || defined(SQW_SMALL) || defined(MEOWKIT)
    s_rotation = DEFAULT_ROTATION;   // landscape: the one way the T-Deck (keyboard down), the small M5 boards and the MeowKit are held
#endif
    s_backgroundLocked = s_prefs.getBool("bglock", false);
    s_brightness = s_prefs.getUChar("bri", 255);
    if (s_brightness < 32) s_brightness = 32;
    s_autoQuiet  = s_prefs.getUChar("autoquiet", 0);
    if (s_autoQuiet != 0 && s_autoQuiet != 5 && s_autoQuiet != 10) s_autoQuiet = 0;
    s_minConf    = (Confidence)s_prefs.getUChar("conf", (uint8_t)Confidence::LOW_CONF);
    if ((uint8_t)s_minConf > (uint8_t)Confidence::HIGH_CONF) s_minConf = Confidence::LOW_CONF;
    s_boringMode = s_prefs.getBool("boring", false);
    // BLACK only exists while boring mode does. A board that saved it and
    // then had boring mode turned off -- or one restored from someone
    // else's settings -- would otherwise boot to a flat screen with the
    // option missing from the ring, and no way to cycle out of it.
    // Only RADAR is offered now (see backgroundSelectable()). A board saved on
    // anything else -- an older choice, the retired TUNNEL or MULESKIN, BLACK
    // from boring mode -- comes up on RADAR rather than on a background the
    // picker can no longer reach or leave.
    if (!backgroundSelectable(s_background)) s_background = Background::RADAR;
    s_powerSaver   = s_prefs.getBool("pwrOn", DEFAULT_POWER_SAVER);
#if SQW_WIFI_5G
    s_wifi5        = s_prefs.getBool("wifi5", true);
#endif
#if defined(TWATCH_S3)
    // Once per watch: POWER SAVER on. The default only reaches a watch that
    // never saved the switch, and every watch that went through the bench
    // builds had it saved OFF -- the radios then never rested and a night on
    // the wrist lasted 2.2 hours. After this one pass, OFF sticks as usual.
    if (!s_prefs.getBool("pwrWatch1", false)) {
        s_powerSaver = true;
        s_prefs.putBool("pwrOn", true);
        s_prefs.putBool("pwrWatch1", true);
    }
#endif
    s_scrTimeoutIx = s_prefs.getUChar("pwrScrnT", DEFAULT_SCR_TIMEOUT_IX);
    s_dimLevel     = s_prefs.getUChar("pwrDim", DEFAULT_DIM_LEVEL);
    s_idleFpsIx    = s_prefs.getUChar("pwrFps", 2);
    s_idleAfterIx  = s_prefs.getUChar("pwrIdleT", 1);
    s_cpuIx        = s_prefs.getUChar("pwrCpu", 0);
    s_bleIx        = s_prefs.getUChar("bleWin", BLE_LISTEN_DEFAULT);
    s_idleCpuIx    = s_prefs.getUChar("idleCpu", IDLE_CPU_DEFAULT);
    if (s_bleIx > 2)     s_bleIx = BLE_LISTEN_DEFAULT;
    if (s_idleCpuIx > 2) s_idleCpuIx = IDLE_CPU_DEFAULT;
    s_wakeOnAlert  = s_prefs.getBool("pwrWake", true);
    s_quietTrack   = s_prefs.getBool("qTrack", true);
    s_privacy      = s_prefs.getBool("privacy", false);
    s_sensing      = s_prefs.getBool("sensing", false);
    s_senseArm     = s_prefs.getUChar("senseArm", 0);
    if (s_senseArm > 2) s_senseArm = 0;
    s_sensePage    = s_prefs.getUChar("sensePg", 0);
    if (s_prefs.getBytesLength("runs") == sizeof s_runs) s_prefs.getBytes("runs", s_runs, sizeof s_runs);
    s_watchPlus    = s_prefs.getBool("wPlus", false);
    // The old on/off switch carries over: a watch that had BUZZ off stays off.
    s_buzzMode     = s_prefs.getUChar("buzzMode", s_prefs.getBool("buzz", true) ? 2 : 0);
    if (s_buzzMode > 3) s_buzzMode = 2;
    s_radioDutyIx  = s_prefs.getUChar("pwrRadio", RADIO_DUTY_DEFAULT);
    if (s_radioDutyIx >= RADIO_DUTY_N) s_radioDutyIx = RADIO_DUTY_DEFAULT;
    // The T-Watch's BUZZ (haptics on an alert) already owns "buzz", and with
    // the opposite default, so the CrowPanel's buzzer keeps its own key.
    s_buzzer       = s_prefs.getBool("buzzer", false);
    s_loraMode     = s_prefs.getUChar("loraMode", 2);
    if (s_loraMode > 2) s_loraMode = 2;
    s_loraFocus    = s_prefs.getUChar("loraFocus", 0);
    s_loraRegion   = s_prefs.getUChar("loraRgn", 0);
    s_loraListen   = s_prefs.getUChar("loraLstn", 3);
    if (s_loraListen > 3) s_loraListen = 3;
    if (s_loraRegion > 3) s_loraRegion = 0;
    // False, every time, unless somebody has said otherwise on this board.
    s_loraLookups  = s_prefs.getBool("loraLkup", false);
    s_loraLkCall   = s_prefs.getBool("loraLkCal", false);
    s_loraLkOgn    = s_prefs.getBool("loraLkOgn", false);
    s_loraLkFeed   = s_prefs.getBool("loraLkMcF", false);
    s_lightOn      = s_prefs.getBool("ltOn", true);
    s_lightAlerts  = s_prefs.getBool("ltAlert", true);
    s_lightIdle    = s_prefs.getUChar("ltIdle", 1);
    s_banter       = s_prefs.getUChar("banter", 2);
    if (s_banter > 3) s_banter = 2;
    s_lightColor   = s_prefs.getUChar("ltColor", 0);
    // Seven steps since v1.25: two dimmer ones went in under the old five,
    // under a new key. A board that saved one of the five keeps its level
    // (old 1..5 is new 3..7) instead of dropping two rungs.
    if (s_prefs.isKey("ltBri7")) s_lightBright = s_prefs.getUChar("ltBri7", 4);
    else                         s_lightBright = (uint8_t)(s_prefs.getUChar("ltBright", 2) + 2);
    s_updateCheck  = s_prefs.getBool("updChk", true);
    s_autoTime     = s_prefs.getBool("autoTime", true);
    s_nightMode    = s_prefs.getUChar("night", 0);
    s_nightPower   = s_prefs.getUChar("nightPwr", 0);
    if (s_nightPower >= NightMode::POWER_N) s_nightPower = 0;
    s_labChannel   = s_prefs.getBool("lab", false);
    // A board set ON before the waiting mode existed keeps updating, and
    // gets the wait: an on/off was all the old key could say.
    if (s_prefs.isKey("autoUpd2")) s_autoUpdate = s_prefs.getUChar("autoUpd2", 0);
    else                           s_autoUpdate = s_prefs.getBool("autoUpd", false) ? 1 : 0;
    if (s_autoUpdate > 2) s_autoUpdate = 0;
    s_pushOn       = s_prefs.getBool("pushOn", false);
    s_prefs.getString("pushUrl", s_pushUrl, sizeof s_pushUrl);
    s_prefs.getString("pushTok", s_pushTok, sizeof s_pushTok);
    s_prefs.getString("pushBtnTok", s_pushBtnTok, sizeof s_pushBtnTok);
    s_prefs.getString("pushName", s_pushName, sizeof s_pushName);
    s_pushWhat     = s_prefs.getUChar("pushWhat", 1);
    s_pushTypes    = s_prefs.getUInt("pushTypes", 0);
    if (s_pushWhat > 3 || (s_pushWhat == 3 && !s_pushTypes)) s_pushWhat = 1;
    s_pushQS       = s_prefs.getUChar("pushQS", 255);
    s_pushQE       = s_prefs.getUChar("pushQE", 255);
    if (s_pushQS > 23 || s_pushQE > 23) s_pushQS = s_pushQE = 255;
    s_pushNight    = s_prefs.getBool("pushNight", true);
    s_pushHome     = s_prefs.getUChar("pushHome", 0); if (s_pushHome > 2) s_pushHome = 0;
    s_pushDaily    = s_prefs.getBool("pushDaily", true);
    if (s_nightMode >= NightMode::PRESET_N) s_nightMode = 0;
    s_timeZone     = s_prefs.getUChar("tz", 10);
    s_tzChosen     = s_prefs.getBool("tzSet", false);
    if (s_timeZone >= Clock::zoneCount()) s_timeZone = 10;
    Clock::applyZone(s_timeZone);
    if (s_lightIdle > 2)                 s_lightIdle = 1;
    if (s_lightColor >= LIGHT_COLOR_N)   s_lightColor = 0;
    if (s_lightBright < 1 || s_lightBright > 7) s_lightBright = 4;
    // A saved index from a build with more steps than this one must not walk
    // off the end of the table.
    if (s_scrTimeoutIx >= SCREEN_TIMEOUTS_N) s_scrTimeoutIx = DEFAULT_SCR_TIMEOUT_IX;
    if (s_idleFpsIx    >= IDLE_FPS_N)        s_idleFpsIx    = 2;
    if (s_idleAfterIx  >= IDLE_AFTER_N)      s_idleAfterIx  = 1;
    if (s_cpuIx        >= CPU_MHZ_N)         s_cpuIx        = 0;
    if (s_dimLevel     > 128)                s_dimLevel     = 16;

    // Every real type defaults ON except the ones in DEFAULT_OFF below.
    uint32_t allTypesOn = 0;
    for (uint8_t t = 1; t < (uint8_t)DetectionType::COUNT; t++) allTypesOn |= (1u << t);
    allTypesOn &= ~DEFAULT_OFF;
    s_typeMask = s_prefs.getUInt("typemask", allTypesOn);
    // A mask saved by an older build only has bits for the types that
    // existed then, so every type added since would come back OFF for
    // anyone who had ever touched the TYPE FILTER screen -- a new
    // detection silently disabled on upgrade, which is the worst way
    // for it to fail. "typecount" records how many types the saved mask
    // was written against; anything above that is a type the user has
    // never had the chance to express an opinion about, so it defaults
    // on like it would for a fresh install.
    s_sqSizeIx = (uint8_t)s_prefs.getUInt("sqsize", 1);
    if (s_sqSizeIx > 2) s_sqSizeIx = 2;

    uint8_t savedCount = (uint8_t)s_prefs.getUInt("typecount", 0);
    if (savedCount && savedCount < (uint8_t)DetectionType::COUNT) {
        for (uint8_t t = savedCount; t < (uint8_t)DetectionType::COUNT; t++) {
            if (DEFAULT_OFF & (1u << t)) continue;   // arrives off, like a fresh install
            s_typeMask |= (1u << t);
        }
        s_prefs.putUInt("typemask", s_typeMask);
        s_prefs.putUInt("typecount", (uint32_t)DetectionType::COUNT);
    }

    Theme::applyPalette(s_palette);
}

uint8_t paletteIndex() { return s_palette; }

void cyclePalette() {
    s_palette = (uint8_t)((s_palette + 1) % Theme::PALETTE_COUNT);
    s_prefs.putUChar("pal", s_palette);
    Theme::applyPalette(s_palette);
}

Background background() { return s_background; }

bool backgroundSelectable(Background b) {
    // RADAR is the one background on offer. The others keep their numbers --
    // the choice is saved to NVS as a raw byte -- and their drawing code, but
    // the BACKGROUND row and the edge taps can only land here, and load()
    // moves a board saved on any of them to it.
    return b == Background::RADAR;
}

// Both directions skip anything not currently selectable, so BLACK simply
// is not in the ring until boring mode puts it there. Bounded by
// BACKGROUND_COUNT rather than looping until it finds one: if a future
// change ever made everything unselectable this would spin forever, and a
// hung UI is a worse failure than a background that will not change.
bool previewBackground(Background b) {
    if ((uint8_t)b >= BACKGROUND_COUNT || !backgroundSelectable(b)) return false;
    s_background = b;
    return true;
}

void cycleBackground() {
    for (uint8_t i = 0; i < BACKGROUND_COUNT; i++) {
        s_background = (Background)(((uint8_t)s_background + 1) % BACKGROUND_COUNT);
        if (backgroundSelectable(s_background)) break;
    }
    s_prefs.putUChar("bg", (uint8_t)s_background);
}

void cyclePrevBackground() {
    for (uint8_t i = 0; i < BACKGROUND_COUNT; i++) {
        s_background = (Background)(((uint8_t)s_background + BACKGROUND_COUNT - 1) % BACKGROUND_COUNT);
        if (backgroundSelectable(s_background)) break;
    }
    s_prefs.putUChar("bg", (uint8_t)s_background);
}

bool inverted() { return s_inverted; }

void toggleInvert() {
    s_inverted = !s_inverted;
    s_prefs.putBool("inv", s_inverted);
}

bool rgbSwapped() { return s_rgbSwapped; }

void toggleRgbSwap() {
    s_rgbSwapped = !s_rgbSwapped;
    s_prefs.putBool("rgbswap", s_rgbSwapped);
}

bool colorChecked() { return s_colorChecked; }

void markColorChecked() {
    s_colorChecked = true;
    s_prefs.putBool("colorchk", true);
}

#if defined(TAB5)
bool tab5Flip() { return s_tab5Flip; }
void setTab5Flip(bool on) { s_tab5Flip = on; s_prefs.putBool("t5flip", on); }
bool tab5Checked() { return s_tab5Checked; }
void markTab5Checked() { s_tab5Checked = true; s_prefs.putBool("t5chk", true); }
void resetTab5Check() {
    s_tab5Checked = false; s_prefs.putBool("t5chk", false);
    s_tab5Flip = false;    s_prefs.putBool("t5flip", false);
}
#endif

bool infoPrimerShown() { return s_infoPrimerShown; }

void markInfoPrimerShown() {
    s_infoPrimerShown = true;
    s_prefs.putBool("infoprimer", true);
}

bool pocketNoteShown() { return s_pocketNoteShown; }

void markPocketNoteShown() {
    s_pocketNoteShown = true;
    s_prefs.putBool("pocketnote", true);
}

bool auraShown() { return s_aura; }

void toggleAura() {
    s_aura = !s_aura;
    s_prefs.putBool("aura", s_aura);
}

bool rotationLocked() { return s_rotationLocked; }

void toggleRotationLock() {
    s_rotationLocked = !s_rotationLocked;
    s_prefs.putBool("rotlock", s_rotationLocked);
}

uint8_t rotation() { return s_rotation; }

void saveRotation(uint8_t r) {
    s_rotation = r;
    s_prefs.putUChar("rot", r);
}

bool backgroundLocked() { return s_backgroundLocked; }

void toggleBackgroundLocked() {
    s_backgroundLocked = !s_backgroundLocked;
    s_prefs.putBool("bglock", s_backgroundLocked);
}

bool        lightOn()         { return s_lightOn; }
bool        lightAlerts()     { return s_lightAlerts; }
uint8_t     lightIdle()       { return s_lightIdle; }
uint8_t     lightColor()      { return s_lightColor; }
uint8_t     lightBrightness() { return s_lightBright; }
const char* lightIdleName()   { return LIGHT_IDLE_NAMES[s_lightIdle > 2 ? 1 : s_lightIdle]; }
const char* lightColorName()  { return LIGHT_COLOR_NAMES[s_lightColor < LIGHT_COLOR_N ? s_lightColor : 0]; }
void toggleLight()         { s_lightOn = !s_lightOn;         s_prefs.putBool("ltOn", s_lightOn); }
void toggleLightAlerts()   { s_lightAlerts = !s_lightAlerts; s_prefs.putBool("ltAlert", s_lightAlerts); }
void cycleLightIdle()      { s_lightIdle = (uint8_t)((s_lightIdle + 1) % 3);            s_prefs.putUChar("ltIdle", s_lightIdle); }
uint8_t     banter()       { return s_banter; }
const char* banterName()   { return BANTER_NAMES[s_banter > 3 ? 2 : s_banter]; }
float       banterScale()  { return BANTER_SCALE[s_banter > 3 ? 2 : s_banter]; }
// Quiet to loud: IMPORTANT, LESS, NORMAL, MORE, round again.
void cycleBanter()         { s_banter = (uint8_t)((s_banter + 1) % 4);                 s_prefs.putUChar("banter", s_banter); }
void cycleLightColor() {
    // THEME -> BACKGROUND -> RED ... WHITE -> THEME.
    if      (s_lightColor == 0)  s_lightColor = 10;
    else if (s_lightColor == 10) s_lightColor = 1;
    else if (s_lightColor >= 9)  s_lightColor = 0;
    else                         s_lightColor++;
    s_prefs.putUChar("ltColor", s_lightColor);
}
void cycleLightBrightness() { s_lightBright = (uint8_t)(s_lightBright % 7 + 1);          s_prefs.putUChar("ltBri7", s_lightBright); }
bool updateCheck()          { return s_updateCheck; }
void toggleUpdateCheck()    { s_updateCheck = !s_updateCheck; s_prefs.putBool("updChk", s_updateCheck); }
bool autoTime()             { return s_autoTime; }
void toggleAutoTime()       { s_autoTime = !s_autoTime; s_prefs.putBool("autoTime", s_autoTime); }
uint8_t nightMode()         { return s_nightMode; }
uint8_t nightPower()        { return s_nightPower; }
void cycleNightPower() {
#if defined(TWATCH_S3)
    // The watch rests its radios on its own duty cycle (RADIOS): DARK only.
    s_nightPower = s_nightPower ? 0 : 1;
#else
    s_nightPower = (uint8_t)((s_nightPower + 1) % NightMode::POWER_N);
#endif
    s_prefs.putUChar("nightPwr", s_nightPower);
}
bool labChannel()           { return s_labChannel; }
bool    autoUpdate()        { return s_autoUpdate != 0; }
uint8_t autoUpdateMode()    { return s_autoUpdate; }
void    cycleAutoUpdate()   { s_autoUpdate = (uint8_t)((s_autoUpdate + 1) % 3); s_prefs.putUChar("autoUpd2", s_autoUpdate); }
uint32_t autoSeen(const char* version, uint32_t now) {
    char had[16] = "";
    s_prefs.getString("auVer", had, sizeof had);
    if (version && strcmp(had, version) != 0) {
        s_prefs.putString("auVer", version);
        s_prefs.putUInt("auSeen", now);
        return now;
    }
    return s_prefs.getUInt("auSeen", now);
}
bool        pushOn()        { return s_pushOn && s_pushUrl[0]; }
void        togglePush()    { s_pushOn = !s_pushOn && s_pushUrl[0]; s_prefs.putBool("pushOn", s_pushOn); }
const char* pushUrl()       { return s_pushUrl; }
const char* pushToken()     { return s_pushTok; }
// Stored as given, if it fits; "-" or "" clears. The NVS shim and the real
// store both refuse an empty string, so a cleared value is removed instead.
static void setText(const char* key, char* dst, size_t cap, const char* v) {
    if (!v || !v[0] || (v[0] == '-' && !v[1])) { dst[0] = '\0'; s_prefs.remove(key); return; }
    if (strlen(v) >= cap) return;
    strcpy(dst, v);
    s_prefs.putString(key, dst);
}
void setPushUrl(const char* url)     { setText("pushUrl", s_pushUrl, sizeof s_pushUrl, url); if (!s_pushUrl[0] && s_pushOn) togglePush(); }
void setPushToken(const char* token) { setText("pushTok", s_pushTok, sizeof s_pushTok, token); }
const char* pushBtnToken()  { return s_pushBtnTok; }
void setPushBtnToken(const char* token) { setText("pushBtnTok", s_pushBtnTok, sizeof s_pushBtnTok, token); }
const char* pushName()        { return s_pushName; }
// It goes into an HTTP header, so only characters that are safe there -- and
// that read well at the front of a notification -- are kept.
void setPushName(const char* name) {
    char clean[16];
    size_t n = 0;
    for (const char* p = name; p && *p && n < sizeof clean - 1; p++) {
        const char c = *p;
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
            c == ' ' || c == '-' || c == '_' || c == '\'' || c == '.')
            clean[n++] = c;
    }
    while (n && clean[n - 1] == ' ') n--;
    clean[n] = '\0';
    setText("pushName", s_pushName, sizeof s_pushName, (n == 1 && clean[0] == '-') ? "" : clean);
}
uint8_t pushWhat()                { return s_pushWhat; }
void    cyclePushWhat()           { setPushWhat((uint8_t)((s_pushWhat + 1) % (s_pushTypes ? 4 : 3))); }
void    setPushWhat(uint8_t w)    { if (w > 3 || (w == 3 && !s_pushTypes)) return; s_pushWhat = w; s_prefs.putUChar("pushWhat", w); }
uint32_t pushTypes()              { return s_pushTypes; }
void    setPushTypes(uint32_t m)  {
    s_pushTypes = m;
    s_prefs.putUInt("pushTypes", m);
    if (!m && s_pushWhat == 3) setPushWhat(1);
}
uint8_t pushQuietStart()          { return s_pushQS; }
uint8_t pushQuietEnd()            { return s_pushQE; }
void    setPushQuiet(uint8_t a, uint8_t b) {
    if (a > 23 || b > 23 || a == b) a = b = 255;
    s_pushQS = a; s_pushQE = b;
    s_prefs.putUChar("pushQS", a);
    s_prefs.putUChar("pushQE", b);
}
bool    pushNightWithYou()        { return s_pushNight; }
void    togglePushNightWithYou()  { s_pushNight = !s_pushNight; s_prefs.putBool("pushNight", s_pushNight); }
uint8_t pushHome()                { return s_pushHome; }
void    cyclePushHome()           { s_pushHome = (uint8_t)((s_pushHome + 1) % 3); s_prefs.putUChar("pushHome", s_pushHome); }
bool    pushSummary()             { return s_pushDaily; }
void    togglePushSummary()       { s_pushDaily = !s_pushDaily; s_prefs.putBool("pushDaily", s_pushDaily); }
uint32_t pushSummaryDay()         { return s_prefs.getUInt("pushSumDay", 0); }
void    setPushSummaryDay(uint32_t d) { s_prefs.putUInt("pushSumDay", d); }
void toggleLabChannel()     { s_labChannel = !s_labChannel; s_prefs.putBool("lab", s_labChannel); }
void cycleNightMode()       { s_nightMode = (uint8_t)((s_nightMode + 1) % NightMode::PRESET_N); s_prefs.putUChar("night", s_nightMode); }
uint8_t     timeZone()      { return s_timeZone; }
const char* timeZoneName()  { return Clock::zoneName(s_timeZone); }
bool        timeZoneChosen(){ return s_tzChosen; }
void markTimeZoneChosen() {
    if (!s_tzChosen) { s_tzChosen = true; s_prefs.putBool("tzSet", true); }
}
void setTimeZone(uint8_t i) {
    if (i >= Clock::zoneCount()) return;
    s_timeZone = i;
    s_prefs.putUChar("tz", s_timeZone);
    markTimeZoneChosen();
    Clock::applyZone(s_timeZone);
}
// The arrows on the card and the SYSTEM row step without marking the zone
// chosen: only THIS IS RIGHT, the row's own tap, or the flasher does that.
void cycleTimeZone()     { stepTimeZone(1); markTimeZoneChosen(); }
void stepTimeZone(int dir) {
    s_timeZone = Clock::zoneStep(s_timeZone, dir);
    s_prefs.putUChar("tz", s_timeZone);
    Clock::applyZone(s_timeZone);
}

bool boringMode() { return s_boringMode; }

void toggleBoringMode() {
    s_boringMode = !s_boringMode;
    s_prefs.putBool("boring", s_boringMode);
    // Turning boring mode off strands anyone sitting on BLACK: the option
    // is gone from the ring, and without this they would be looking at a
    // flat screen with no way to cycle out of it.
    if (!s_boringMode && s_background == Background::BLACK) {
        s_background = Background::RADAR;
        s_prefs.putUChar("bg", (uint8_t)s_background);
    }
}

uint8_t brightness() { return s_brightness; }

void adjustBrightness(int8_t delta) {
    int16_t v = (int16_t)s_brightness + delta;
    if (v < 32) v = 32;
    if (v > 255) v = 255;
    s_brightness = (uint8_t)v;
    s_prefs.putUChar("bri", s_brightness);
}

Confidence minConfidence() { return s_minConf; }

// On the watch, POWER SAVER holds AUTO SNOOZE at five at most. Every alert
// lights the screen and buzzes, and a night of two Ring cameras coming back
// every two and a half minutes was about ninety of them: most of a battery.
#if defined(TWATCH_S3)
static bool autoQuietForced() { return s_powerSaver && (s_autoQuiet == 0 || s_autoQuiet > 5); }
uint8_t autoQuietAfter() { return autoQuietForced() ? 5 : s_autoQuiet; }
#else
uint8_t autoQuietAfter() { return s_autoQuiet; }
#endif

const char* autoQuietLabel() {
#if defined(TWATCH_S3)
    if (autoQuietForced()) return "SAVER 5";
#endif
    switch (s_autoQuiet) {
        case 5:  return "AFTER 5";
        case 10: return "AFTER 10";
        default: return "OFF";
    }
}

void cycleAutoQuiet() {
    s_autoQuiet = (s_autoQuiet == 0) ? 5 : (s_autoQuiet == 5 ? 10 : 0);
    s_prefs.putUChar("autoquiet", s_autoQuiet);
}

void cycleMinConfidence() {
    uint8_t next = (uint8_t)s_minConf + 1;
    if (next > (uint8_t)Confidence::HIGH_CONF) next = 0;
    s_minConf = (Confidence)next;
    s_prefs.putUChar("conf", next);
}

const char* minConfidenceLabel() {
    switch (s_minConf) {
        case Confidence::LOW_CONF:  return "ALL";
        case Confidence::MED_CONF:  return "MED+";
        case Confidence::HIGH_CONF: return "HIGH ONLY";
        default:                    return "?";
    }
}

// SMALL / MEDIUM / LARGE. LARGE is 100 and is the default, so a board that
// has never been told otherwise draws him exactly as it always did.
static const uint8_t     SQ_SIZE_PCT[3]   = { 70, 85, 100 };
static const char* const SQ_SIZE_LABEL[3] = { "SMALL", "MEDIUM", "LARGE" };
static const uint8_t     SQ_SIZE_N        = 3;


uint16_t mascotPaceMs() { return s_mascotPace; }
void setMascotPaceMs(uint16_t ms) {
    s_mascotPace = ms < 10 ? 10 : (ms > 500 ? 500 : ms);
    s_prefs.putUInt("pace", s_mascotPace);
}
uint8_t mascotTempoPct() { return s_mascotTempo; }
void setMascotTempoPct(uint8_t pct) {
    s_mascotTempo = pct < 50 ? 50 : (pct > 200 ? 200 : pct);
    s_prefs.putUChar("tempo", s_mascotTempo);
}

uint8_t muleskinSizePct() {
    return SQ_SIZE_PCT[s_sqSizeIx < SQ_SIZE_N ? s_sqSizeIx : (uint8_t)(SQ_SIZE_N - 1)];
}
const char* muleskinSizeLabel() {
    return SQ_SIZE_LABEL[s_sqSizeIx < SQ_SIZE_N ? s_sqSizeIx : (uint8_t)(SQ_SIZE_N - 1)];
}
void cycleMuleSkinSize() {
    s_sqSizeIx = (uint8_t)((s_sqSizeIx + 1) % SQ_SIZE_N);
    s_prefs.putUInt("sqsize", s_sqSizeIx);
}

bool typeEnabled(DetectionType t) {
    uint8_t idx = (uint8_t)t;
    if (idx == 0 || idx >= (uint8_t)DetectionType::COUNT) return true;  // UNKNOWN, or out of range -- never gated
    // MY ALERTS has no row in TYPE FILTER: the list is its switch, and an
    // empty list matches nothing.
    if (t == DetectionType::MINE) return true;
    return (s_typeMask & (1u << idx)) != 0;
}

// The catalogue (state.h), then MOTION on the boards that can raise it.
uint8_t filterTypeCount() {
#if defined(SENSE_CYD_APP)
    return (uint8_t)(CATALOGUE_N + 1);
#else
    return CATALOGUE_N;                        // no HUMAN SENSING: nothing raises MOTION
#endif
}

DetectionType filterTypeAt(uint8_t i) {
    return i < CATALOGUE_N ? catalogueAt(i) : DetectionType::MOTION;
}

static bool filterable(DetectionType t) {
    for (uint8_t i = 0; i < filterTypeCount(); i++)
        if (filterTypeAt(i) == t) return true;
    return false;
}

void toggleType(DetectionType t) {
    if (!filterable(t)) return;
    const uint8_t idx = (uint8_t)t;
    s_typeMask ^= (1u << idx);
    s_prefs.putUInt("typemask", s_typeMask);
    // Stamped alongside the mask so a later firmware can tell which
    // types this mask was written against -- see load()'s upgrade path.
    s_prefs.putUInt("typecount", (uint32_t)DetectionType::COUNT);
}

uint8_t enabledTypeCount() {
    uint8_t n = 0;
    for (uint8_t i = 0; i < filterTypeCount(); i++)
        if (s_typeMask & (1u << (uint8_t)filterTypeAt(i))) n++;
    return n;
}

}
