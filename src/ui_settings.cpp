// MuleSkin-CYD — settings screen implementation
#include "ui_settings.h"
#include "buzzer.h"
#include "night_mode.h"
#include "wardrive.h"
#include "wigle_up.h"   // the WARDRIVE page's upload rows
#if defined(CYD_GPS)
#include "gnss.h"       // ...and its GPS row
#include "clock.h"
#endif
#if MULESKIN_LORA
#include "ui_lorachat.h"
#endif
#include "ota_core.h"
#include "ota_wifi.h"
#include "theme.h"
#include "privacy.h"
#include "settings.h"
#include "sense_motion.h"
#include "security.h"
#include "ignore_list.h"
#include "my_alerts.h"
#include "muleskin.h"
#include "dex.h"
#include "ui_dex.h"
#include <Arduino.h>

// Was 16, which put the first row's top edge 4px ABOVE the bottom of the
// title bar's 20px icon box (Theme::ICON_BOX_H) -- so the strip a thumb
// reaches for to open/close this screen overlapped the first row's tap
// target, and the miss landed on whatever sat at the top of the list.
// 32 leaves 12px of clear space under the icons. Shared by computeGeom()
// for both drawing and hit-testing, so the rows and their tap targets
// move together.
static const int TOP_MARGIN = 32;

// One scroll position per page, not one shared: see SettingsPage in the header.
static SettingsPage s_page = SettingsPage::MAIN;
static int g_scrollFor[5] = { 0, 0, 0, 0, 0 };
#define g_scroll (g_scrollFor[(uint8_t)s_page])

// BACK is pinned along the bottom now. Height of that strip, reserved out of
// the body so the last row cannot hide underneath it.
// Its own copy, kept in step with Theme's -- the list stops above this
// strip, so a disagreement puts the last row under it, untappable.
#define PINNED_BACK_H (Theme::pinnedBackH(screenW))

// Whether a watch/hunt target exists. Set every tick from the engine, read by
// buildDisplayList() -- which has no engine of its own, and is called by the
// hit test as well as the draw. Same pattern ui_clear.cpp uses for its crowd.
static bool s_hasWatch = false, s_hasHunt = false;
static char s_watchLabel[24] = "", s_huntLabel[24] = "";
// The DEX row's count, for the same reason.
static uint8_t s_dexCaught = 0;

// Fixed display order, grouped so a colored section header can sit
// above each cluster (see groupFor()/RowGroupId below) -- CALIBRATE/
// DIAGNOSTICS used to sit between BEHAVIOR and MULESKIN rows, which
// only worked because nothing before this cared about contiguous
// groups. MuleSkin-only rows (customizing a character "boring mode"
// has turned off) are filtered out by visibleRows() below rather than
// removed here, so their SettingsRow values stay stable regardless of
// which mode is active.
#if defined(FREENOVE_S3) || defined(FREENOVE_S3_35) || defined(MARAUDER_V8) || defined(TDECK_PLUS) || defined(WS_C5_35) || defined(E32R28T) || defined(MEOWKIT)
void boardBatteryLine(char* out, size_t n);    // main_boards.inc: the divider on GPIO9
#endif
#if defined(TWATCH_S3)
void twatchBatteryLine(char* out, size_t n);   // main_boards.inc, where the power chip lives
uint8_t twatchGpsState();                      // main.cpp: 0 off, 1 starting, 2 no fix, 3 fix
int  twatchChipC();                            // main_boards.inc: the chip's temperature, cached
#endif

static const SettingsRow ALL_ROWS[] = {
#if defined(TWATCH_S3)
    // The watch's own page, first: what only a watch has to think about grew
    // to ten rows, so the main list carries one row that opens it.
    SettingsRow::WATCH_SETTINGS,
#endif
    SettingsRow::BORING_MODE, SettingsRow::CONFIDENCE, SettingsRow::AUTO_QUIET,
#if SQW_HAS_BUZZER
    // Beside ALERT FILTER and AUTO SNOOZE because it is about alerts: one
    // switch, not a page of knobs like the light. Compiled only for the
    // board with a buzzer, so the emulator (no board macro) never lists it.
    SettingsRow::BUZZER,
#endif
    SettingsRow::PUSH_ALERTS,
    SettingsRow::PUSH_WHAT,
    SettingsRow::PUSH_NIGHT,
    SettingsRow::PUSH_HOME,
    SettingsRow::PUSH_DAILY,
#if SQW_WIFI_5G
    // What the sniffer listens to, beside what it does with what it hears.
    // Only on a chip that has 5 GHz, so every other board's list is as it was.
    SettingsRow::WIFI_BANDS,
#endif
    SettingsRow::DETECTION_FILTER,
    // The owner's own WiFi names, between what the board filters out and
    // what it has been told to ignore.
    SettingsRow::MY_ALERTS,
    SettingsRow::IGNORED_DEVICES,
#if defined(SENSE_CYD_APP)
    // Beside what the detector listens for: what the board's radio senses
    // (the detector paused while HUMAN SENSING is up; upstream SquachWatch v1.42).
    SettingsRow::SENSING,
    // ...and the same without its screen: the room watched, detector paused.
    // Not on the Tab5: it senses on a Monster C5 that may not be plugged in,
    // and an armed board with none would pause the detector for nothing.
#if !defined(TAB5)
    SettingsRow::SENSE_ARM,
#endif
#endif
    // APPEARANCE opens the display page -- see APPEARANCE_ROWS. It sat at the
    // very top of this list, which put it under the first thumb that opened
    // the screen and got pressed by accident. Down here it sits with the other
    // rows that open a page rather than change a value.
    SettingsRow::APPEARANCE,
    // SIZE, OUTFIT, PET and SHADES COLOR all live on the APPEARANCE page now
    // -- see APPEARANCE_ROWS. Everything about how he LOOKS is on one page;
    // what stays here is what he DOES.
    SettingsRow::REPLAY_INTRO, SettingsRow::SHOW_OFF, SettingsRow::VIEW_DIARY,
    SettingsRow::DEX,
    SettingsRow::POWER_SAVER,
#if defined(CYD_GPS)
    SettingsRow::WARDRIVE_PAGE,    // WARDRIVE and what it is doing; opens the WARDRIVE page
#endif
#if defined(ESP32) && !defined(TWATCH_S3)
    SettingsRow::CHARGE_MODE,
#endif
#if !defined(STICKS3)   // a PIN on two buttons is misery: the StickS3 never locks (security.cpp)
    SettingsRow::SECURITY,
#endif
    // CALIBRATE, CHECK COLORS, DIAGNOSTICS and RESET STATS moved behind the
    // SYSTEM row -- see SYSTEM_ROWS. They are the four you touch once a year,
    // and they were sitting below everything you actually adjust.
    SettingsRow::SYSTEM,
    // No BACK here: it is pinned to the bottom edge instead, so it is reachable
    // from anywhere in the list rather than only from the end of it.
};
static const uint8_t ALL_ROWS_N = sizeof(ALL_ROWS) / sizeof(ALL_ROWS[0]);

// The APPEARANCE page: everything about how HE looks, then everything about
// how the SCREEN looks. The Legend's aura only gets a row once he has an aura
// to put out.
static const SettingsRow APPEARANCE_ROWS[] = {
    // How HE looks comes first -- these are the rows people open this page to
    // change, and they were a scroll away on the main list. AURA only
    // appears once it has been earned; see buildDisplayList().
    SettingsRow::MULESKIN_SIZE, SettingsRow::OUTFIT, SettingsRow::PET,
    SettingsRow::SHADES_COLOR, SettingsRow::BANTER, SettingsRow::AURA,
    // Then how the SCREEN looks.
    // No LOCK BACKGROUND: with RADAR the only background there is nothing to
    // cycle away from by accident.
    SettingsRow::THEME, SettingsRow::BACKGROUND, SettingsRow::BRIGHTNESS, SettingsRow::NIGHT_MODE,
    SettingsRow::NIGHT_POWER,
    SettingsRow::INVERT, SettingsRow::RGB_SWAP, SettingsRow::ROTATION_LOCK,
    // And the one light that is not on the screen at all.
    SettingsRow::STATUS_LIGHT,
};

#if defined(TWATCH_S3)
// The WATCH SETTINGS page: the battery first (a reading), then the knobs that
// decide how long it lasts, then the buzz, then the tools.
static const SettingsRow WATCH_ROWS[] = {
    SettingsRow::WATCH_BATTERY, SettingsRow::WATCH_WARDRIVE, SettingsRow::WATCH_QUIET_TAGS,
#if MULESKIN_LORA
    SettingsRow::WATCH_LORA_CHATS, SettingsRow::WATCH_LORA,
#endif
    SettingsRow::WATCH_RADIO, SettingsRow::WATCH_LISTEN,
    SettingsRow::WATCH_IDLE_CPU, SettingsRow::WATCH_BUZZ,
    SettingsRow::WATCH_TEMP,
};
static const uint8_t WATCH_ROWS_N = sizeof(WATCH_ROWS) / sizeof(WATCH_ROWS[0]);
#endif

#if defined(CYD_GPS)
// The WARDRIVE page: the switch, what it is doing, and where the log goes --
// to WiGLE by itself on the boards that can, from the web flasher otherwise.
static const SettingsRow WD_ROWS[] = {
    SettingsRow::WATCH_WARDRIVE, SettingsRow::WD_GPS, SettingsRow::WD_COUNT, SettingsRow::WD_KEPT,
#if SQW_WIGLE_UPLOAD
    SettingsRow::WD_UPLOAD, SettingsRow::WD_AUTO, SettingsRow::WD_KEY, SettingsRow::WD_LAST,
#else
    SettingsRow::WD_WEB,
#endif
};
static const uint8_t WD_ROWS_N = sizeof(WD_ROWS) / sizeof(WD_ROWS[0]);
#endif

// The SYSTEM page: the rarely-needed machinery, off the main list.
static const SettingsRow SYSTEM_ROWS[] = {
    SettingsRow::PRIVACY,
#if defined(FREENOVE_S3) || defined(FREENOVE_S3_35) || defined(MARAUDER_V8) || defined(TDECK_PLUS) || defined(WS_C5_35) || defined(E32R28T) || defined(MEOWKIT)
    SettingsRow::BOARD_BATTERY,
#endif
#if defined(ESP32) && !defined(TWATCH_S3)
    SettingsRow::LAST_RUN,
#endif
#if !defined(SQW_SMALL)   // no touch panel to calibrate on the StickS3 or the Cardputer
    SettingsRow::CALIBRATE,
#endif
    SettingsRow::CHECK_COLORS,
    SettingsRow::DIAGNOSTICS, SettingsRow::UPDATE_FIRMWARE, SettingsRow::UPDATE_CHECK, SettingsRow::UPDATE_CHANNEL, SettingsRow::AUTO_UPDATE,
#if !defined(STICKS3)   // no WiFi password on two buttons: the StickS3 updates over Bluetooth
    SettingsRow::WIFI_NETWORKS,
#endif
    SettingsRow::TIME_ZONE, SettingsRow::AUTO_TIME, SettingsRow::RESET_STATS,
};
static const uint8_t SYSTEM_ROWS_N = sizeof(SYSTEM_ROWS) / sizeof(SYSTEM_ROWS[0]);

static const uint8_t APPEARANCE_ROWS_N = sizeof(APPEARANCE_ROWS) / sizeof(APPEARANCE_ROWS[0]);
// The display buffers below are sized off the longest of the lists (the
// SYSTEM page's is checked against it just below).
// It used to be the main one, until that list lost its NICKNAME row and
// the APPEARANCE page outgrew it.
static const uint8_t LIST_MAX_N = APPEARANCE_ROWS_N > ALL_ROWS_N ? APPEARANCE_ROWS_N : ALL_ROWS_N;
static_assert(SYSTEM_ROWS_N <= LIST_MAX_N, "the display list is sized off LIST_MAX_N");
#if defined(TWATCH_S3)
static_assert(WATCH_ROWS_N <= LIST_MAX_N, "the display list is sized off LIST_MAX_N");
#endif
#if defined(CYD_GPS)
static_assert(WD_ROWS_N <= LIST_MAX_N, "the display list is sized off LIST_MAX_N");
#endif
// Kept as a thin shim over s_page so nothing that reads it has to change.
#define s_appearance (s_page == SettingsPage::APPEARANCE)

// Rows that boring mode switches off. They are now DRAWN, greyed, with the
// reason in place of the value -- a hidden row and a row that was never there
// look identical, so somebody looking for OUTFIT after turning boring mode on
// had no way to learn where it went.
//
// This is deliberately NOT how unearned things behave: PET and AURA stay
// hidden entirely (see buildDisplayList), because a greyed-out row saying
// "not found yet" hands over the existence of a secret.
static bool isMuleSkinOnlyRow(SettingsRow r) {
    return r == SettingsRow::REPLAY_INTRO || r == SettingsRow::SHOW_OFF ||
           // NOT Appearance: it is the only way to theme, background,
           // brightness, invert, colour order and rotation lock, none of which
           // are about MuleSkin. Listed here for one hour and boring mode lost
           // its brightness control -- see groupFor(), which moves the row to
           // SYSTEM in that mode instead of hiding it.
           r == SettingsRow::SHADES_COLOR || r == SettingsRow::MULESKIN_SIZE ||
           r == SettingsRow::OUTFIT ||
           r == SettingsRow::PET || r == SettingsRow::AURA;
}

enum class RowGroupId : uint8_t { APPEARANCE, BEHAVIOR, MULESKIN, SYSTEM, WATCH, WARDRIVE };

static RowGroupId groupFor(SettingsRow r) {
    // Appearance sits with the MuleSkin rows because that is where it was asked
    // for and where a thumb opening this screen will not hit it by accident.
    // Boring mode filters every OTHER row in that group, though, and a lone
    // "APPEARANCE" under a MULESKIN heading in a mode with no MuleSkin reads as
    // a leftover. It goes to SYSTEM there -- still reachable, which is the
    // part that matters, since the display rows live behind it.
    if (r == SettingsRow::APPEARANCE && Settings::boringMode()) return RowGroupId::SYSTEM;
#if defined(CYD_GPS)
    // The row that opens the page sits under its neighbor's heading (a CYD
    // has no WATCH heading); the page's own rows under WARDRIVE.
    if (r == SettingsRow::WARDRIVE_PAGE) return groupFor(SettingsRow::POWER_SAVER);
    switch (r) {
        case SettingsRow::WATCH_WARDRIVE: case SettingsRow::WD_GPS: case SettingsRow::WD_COUNT:
        case SettingsRow::WD_KEPT: case SettingsRow::WD_UPLOAD: case SettingsRow::WD_AUTO:
        case SettingsRow::WD_KEY: case SettingsRow::WD_LAST: case SettingsRow::WD_WEB:
            return RowGroupId::WARDRIVE;
        default: break;
    }
#endif
    switch (r) {
        case SettingsRow::WATCH_BATTERY:
        case SettingsRow::WATCH_RADIO:
        case SettingsRow::WATCH_LISTEN:
        case SettingsRow::WATCH_IDLE_CPU:
        case SettingsRow::WATCH_BUZZ:
        case SettingsRow::WATCH_SETTINGS:
        case SettingsRow::WATCH_TEMP:
        case SettingsRow::WATCH_WARDRIVE:
        case SettingsRow::WATCH_LORA:
        case SettingsRow::WATCH_LORA_CHATS:
        case SettingsRow::WATCH_QUIET_TAGS:
            return RowGroupId::WATCH;
        case SettingsRow::THEME:
        case SettingsRow::BACKGROUND:
        case SettingsRow::BACKGROUND_LOCK:
        case SettingsRow::BRIGHTNESS:
        case SettingsRow::NIGHT_MODE:
        case SettingsRow::NIGHT_POWER:
        case SettingsRow::INVERT:
        case SettingsRow::RGB_SWAP:
        case SettingsRow::ROTATION_LOCK:
        case SettingsRow::STATUS_LIGHT:
        case SettingsRow::SHADES_COLOR:
        case SettingsRow::AURA:
        // SIZE, OUTFIT and PET moved onto the APPEARANCE page with the rest of
        // how he looks. They answer APPEARANCE rather than MULESKIN so the page
        // draws under one header instead of splitting in two.
        case SettingsRow::MULESKIN_SIZE:
        case SettingsRow::OUTFIT:
        case SettingsRow::PET:
        case SettingsRow::BANTER:
            return RowGroupId::APPEARANCE;
        case SettingsRow::BORING_MODE:
        case SettingsRow::CONFIDENCE:
        case SettingsRow::AUTO_QUIET:
#if SQW_HAS_BUZZER
        case SettingsRow::BUZZER:
#endif
        case SettingsRow::PUSH_ALERTS:
        case SettingsRow::PUSH_WHAT:
        case SettingsRow::PUSH_NIGHT:
        case SettingsRow::PUSH_HOME:
        case SettingsRow::PUSH_DAILY:
#if SQW_WIFI_5G
        case SettingsRow::WIFI_BANDS:
#endif
        case SettingsRow::DETECTION_FILTER:
        case SettingsRow::MY_ALERTS:
        case SettingsRow::IGNORED_DEVICES:
#if defined(SENSE_CYD_APP)
        case SettingsRow::SENSING:
        case SettingsRow::SENSE_ARM:
#endif
            return RowGroupId::BEHAVIOR;
        case SettingsRow::APPEARANCE:
        case SettingsRow::REPLAY_INTRO:
        case SettingsRow::VIEW_DIARY:
        case SettingsRow::DEX:
        case SettingsRow::SHOW_OFF:
            return RowGroupId::MULESKIN;
        default:  // CALIBRATE, CHECK_COLORS, DIAGNOSTICS, RESET_STATS, BACK
            return RowGroupId::SYSTEM;
    }
}

static const char* groupName(RowGroupId g) {
    switch (g) {
        case RowGroupId::APPEARANCE: return "APPEARANCE";
        case RowGroupId::BEHAVIOR:   return "BEHAVIOR";
        case RowGroupId::MULESKIN:    return "MULESKIN";
        case RowGroupId::WATCH:      return "WATCH";
        case RowGroupId::WARDRIVE:   return "WARDRIVE";
        default:                     return "SYSTEM";
    }
}

// Picked from colors already in the palette -- nothing new to invent,
// and it means a custom theme preset re-tints these along with
// everything else instead of clashing with it.
static uint16_t groupColor(RowGroupId g) {
    switch (g) {
        case RowGroupId::APPEARANCE: return Theme::CYAN;
        case RowGroupId::BEHAVIOR:   return Theme::AMBER;
        case RowGroupId::MULESKIN:    return Theme::VAPOR_PINK;
        case RowGroupId::WATCH:      return Theme::AMBER;
        case RowGroupId::WARDRIVE:   return Theme::GREEN;
        default:                     return Theme::VAPOR_PURPLE;
    }
}

// One entry per thing actually drawn -- a header or a row -- built
// fresh each tick from whatever visibleRows() currently allows (mode-
// dependent) so a header only ever appears above a group that
// actually has visible rows in it. Shared by drawing and hit-testing
// so a tap always lands on whatever's actually on screen.
struct DisplayItem {
    bool       isHeader;
    RowGroupId group;
    SettingsRow row;   // only meaningful when !isHeader
};

static uint8_t buildDisplayList(DisplayItem* out) {
    SettingsRow rows[LIST_MAX_N + 2];   // + the two tracking rows
    uint8_t n = 0;
    const SettingsRow* src = ALL_ROWS;
    uint8_t            srcN = ALL_ROWS_N;
    if (s_page == SettingsPage::APPEARANCE) { src = APPEARANCE_ROWS; srcN = APPEARANCE_ROWS_N; }
    else if (s_page == SettingsPage::SYSTEM) { src = SYSTEM_ROWS;    srcN = SYSTEM_ROWS_N; }
#if defined(TWATCH_S3)
    else if (s_page == SettingsPage::WATCH)  { src = WATCH_ROWS;     srcN = WATCH_ROWS_N; }
#endif
#if defined(CYD_GPS)
    else if (s_page == SettingsPage::WARDRIVE) { src = WD_ROWS;      srcN = WD_ROWS_N; }
#endif
    // The tracking rows come first on the main page, and only when a target is
    // actually set -- the whole point is that a watch stops being invisible.
    if (s_page == SettingsPage::MAIN) {
        if (s_hasWatch) rows[n++] = SettingsRow::WATCH_TARGET;
        if (s_hasHunt)  rows[n++] = SettingsRow::HUNT_TARGET;
    }
    for (uint8_t i = 0; i < srcN; i++) {
        const SettingsRow r = src[i];
        // Boring mode greys these instead of hiding them -- see
        // isMuleSkinOnlyRow(). They stay in the list; drawing handles the rest.
        // PET and AURA are hidden by not being EARNED rather than by a
        // mode. Showing a permanently-off row for something you have never
        // seen would give the secret away -- and a switch for an aura he
        // does not have yet would be a switch that does nothing.
        // How he looks and what he does on screen: nothing to set while he is
        // never drawn (MuleSkin::MASCOT_SHOWN).
        if (!MuleSkin::MASCOT_SHOWN &&
            (r == SettingsRow::MULESKIN_SIZE || r == SettingsRow::OUTFIT || r == SettingsRow::PET ||
             r == SettingsRow::SHADES_COLOR || r == SettingsRow::AURA || r == SettingsRow::BANTER ||
             r == SettingsRow::REPLAY_INTRO || r == SettingsRow::SHOW_OFF)) continue;
        if (r == SettingsRow::PET && !MuleSkin::petUnlocked()) continue;
        if (r == SettingsRow::AURA && !MuleSkin::hasAura()) continue;
#if defined(TAB5) || defined(CROWPANEL7)
        // Landscape only (main.cpp's SQW_FIXED_LANDSCAPE): nothing to lock.
        if (r == SettingsRow::ROTATION_LOCK) continue;
#endif
        // Not a secret, just impossible: a board without a second app slot or
        // a Bluetooth server has nothing to update into.
        if ((r == SettingsRow::UPDATE_FIRMWARE || r == SettingsRow::UPDATE_CHECK || r == SettingsRow::UPDATE_CHANNEL || r == SettingsRow::AUTO_UPDATE) && !OtaCore::available()) continue;
        // The push rows that tune it only once it is on.
        if ((r == SettingsRow::PUSH_WHAT || r == SettingsRow::PUSH_NIGHT || r == SettingsRow::PUSH_HOME ||
             r == SettingsRow::PUSH_DAILY) &&
            !Settings::pushOn()) continue;
        rows[n++] = r;
    }

    uint8_t count = 0;
    bool haveLastGroup = false;
    RowGroupId lastGroup = RowGroupId::APPEARANCE;
    for (uint8_t i = 0; i < n; i++) {
        RowGroupId g = groupFor(rows[i]);
        // No SYSTEM header over the APPEARANCE page's own BACK.
        //
        // The APPEARANCE row used to be exempt too, back when it sat at the
        // top of the list and read as a heading in its own right. It lives in
        // the MULESKIN cluster now, so that exemption would suppress the
        // MULESKIN header whenever APPEARANCE happened to come first in it.
        const bool headerless = s_appearance && rows[i] == SettingsRow::BACK;
        if (!headerless && (!haveLastGroup || g != lastGroup)) {
            out[count].isHeader = true;
            out[count].group = g;
            count++;
            lastGroup = g;
            haveLastGroup = true;
        }
        out[count].isHeader = false;
        out[count].group = g;
        out[count].row = rows[i];
        count++;
    }
    return count;
}

// Fixed heights at the bigger text size, not "shrink to fit everything
// on one screen" the way this used to work -- doubling the text size
// (the only step available with the built-in GLCD font; no fractional
// sizes) meant not everything could fit anymore regardless, so this
// scrolls now instead, same pattern LOG already uses. Headers
// use the smaller size-1 text, both to distinguish them from real rows
// and to keep them from eating too much vertical space. Needs a live
// TFT_eSPI& since heights depend on actual font metrics -- shared by
// drawing and hit-testing so they can't drift apart.
// BACKGROUND and OUTFIT are the only two rows whose value can collide with
// its own label, and they are worth measuring rather than guessing about.
// The built-in font advances 12px a character at size 2, the label starts at
// x=8, and the value is right-aligned with 18px held back for the scrollbar.
// "WIREFRAME TUNNEL" is sixteen characters, so on a 320-wide screen it ran
// 18px INTO "BACKGROUND" -- and in portrait, at 240 wide, it ran 98px in and
// even "SYNTHWAVE" collided. drawRow() measures neither and clips nothing,
// so they simply overprinted each other.
//
// Giving the value its own line makes that impossible for any name, now or
// later, which is why this beats shrinking the text or truncating it.
static bool isTwoLineRow(SettingsRow r) {
    return r == SettingsRow::BACKGROUND || r == SettingsRow::OUTFIT;
}

static int itemHeight(const DisplayItem& it, int rowH, int headerH, int tallH) {
    if (it.isHeader) return headerH;
    return isTwoLineRow(it.row) ? tallH : rowH;
}

// How far down the list is allowed to go. Scrolling was clamped at the top
// and nowhere else, so the list ran on into empty space: past the end you
// were left looking at background with the rows you wanted somewhere above
// the fold, and the pinned BACK strip sitting under a thumb that had nothing
// left to aim at.
//
// The stop is two rows of slack under the last item rather than a hard
// bottom edge. A list that halts with its last row jammed against the strip
// looks stuck; two rows of air reads as "that is the end" and leaves the
// bottom rows somewhere comfortable to press.
//
// Measured from the END of the list backwards, because the items are not all
// the same height -- BACKGROUND and OUTFIT take two lines, group headers take
// less than a row -- so the answer is not arithmetic on a row count.
static int maxScroll(const DisplayItem* items, uint8_t n,
                     int top, int bodyBottom, int rowH, int headerH, int tallH) {
    int want = (bodyBottom - top) - 2 * rowH;
    if (want < 1) want = 1;            // a screen too short for the slack
    int s = n, used = 0;
    while (s > 0 && used < want) {
        s--;
        used += itemHeight(items[s], rowH, headerH, tallH);
    }
    return s;
}

static void computeGeom(TFT_eSPI& t, int screenH, int& top, int& bodyBottom,
                        int& rowH, int& headerH, int& tallH) {
    top = TOP_MARGIN;
    // The pinned BACK strip owns the bottom of the screen, so the list stops
    // above it -- otherwise the last row draws underneath and cannot be tapped.
    bodyBottom = screenH - Theme::pinnedBackH(t.width()) - 2;
    t.setTextSize(Theme::uiMenuTextSize(t));
    // Two pixels taller than the text strictly needs on each side: a 24 px
    // row was a near miss for a thumb, 26 is not, and seven of them still
    // fit above the BACK strip in landscape. A wide panel draws the row a
    // size bigger, and this carries it: taller letters, taller row, bigger
    // thumb target, all off the one number.
    rowH = t.fontHeight() + Theme::listRowPad();
    const int big = t.fontHeight();
    t.setTextSize(Theme::uiTextSize(t, 1));
    headerH = t.fontHeight() + 6;
    t.setTextSize(1);
    tallH   = t.fontHeight() + big + 7;
}

// Row height is decided in exactly one place, itemHeight() below, shared by
// drawing and hit testing -- if those two ever disagree, a tap lands on the
// row above the one you pressed.

void uiSettingsInit(TFT_eSPI& t) {
    // Arriving at Settings is arriving at its main page, at the top. Scroll memory is for moving BETWEEN pages inside one
    // visit -- carrying it across a fresh entry would drop you mid-list with
    // no idea why.
    s_page = SettingsPage::MAIN;
    for (uint8_t i = 0; i < 5; i++) g_scrollFor[i] = 0;
    // Any pending question dies with the screen. Coming back to Settings and
    // finding a confirm panel still up from last time would be answering
    // something you no longer remember asking.
    uiSettingsSetConfirm(SettingsRow::NONE);
    t.fillRect(0, 0, t.width(), t.height(), Theme::BG);
}

// ---- confirmation panel ---------------------------------------------------
// Which row is waiting to be answered, or NONE. Cleared by main.cpp on either
// button and by uiSettingsInit(), so leaving the screen and coming back never
// lands you on a stale question.
static SettingsRow s_confirmRow = SettingsRow::NONE;

// The text for each row that has a panel. Anything not listed here has no
// panel and uiSettingsSetConfirm() refuses it, which is what stops a future
// row from silently getting a blank dialog.
struct ConfirmText {
    SettingsRow row;
    const char* title;    // Bangers, so uppercase only
    const char* line1;
    const char* line2;
    const char* verb;     // the button that goes through with it
};
static const ConfirmText CONFIRMS[] = {
#if defined(TAB5)
    // On the Tab5 the row is the SCREEN CHECK: the touch and which way up
    // (upstream v1.51.0).
    { SettingsRow::CALIBRATE, "SCREEN CHECK?",
      "Checks the touch and which",
      "way up the picture is.", "CHECK" },
#else
    { SettingsRow::CALIBRATE, "RECALIBRATE?",
      "Replaces the touch calibration",
      "you are using right now.", "CALIBRATE" },
#endif
    // The second line is the part worth stopping for. Outfits earned by
    // detection count are gated on the lifetime total, so zeroing it takes
    // them away again; the ones earned by finding something are not, and
    // stay put.
    { SettingsRow::RESET_STATS, "RESET STATS?",
      "Clears every detection total.",
      "Outfits earned by count re-lock.", "RESET" },
    { SettingsRow::REPLAY_INTRO, "REPLAY INTRO?",
      "Runs the first-boot walkthrough",
      "again, from the top.", "REPLAY" },
};
static const uint8_t CONFIRMS_N = sizeof(CONFIRMS) / sizeof(CONFIRMS[0]);

static const ConfirmText* confirmTextFor(SettingsRow r) {
    for (uint8_t i = 0; i < CONFIRMS_N; i++) if (CONFIRMS[i].row == r) return &CONFIRMS[i];
    return nullptr;
}

// Geometry shared by the drawing and the hit test, same reason every other
// panel in here shares one: two copies drift.
//
// The going-through-with-it button sits on its own row and CANCEL takes the
// full width underneath it. That is the log screen's rule and it applies more
// strongly here: CANCEL is the one you reach for by reflex, and it must not be
// possible to hit the other one instead.
static void settingsConfirmRects(int screenW, int screenH,
                                 int& px, int& py, int& pw, int& ph,
                                 int& okX, int& okY, int& okW, int& okH,
                                 int& cnX, int& cnY, int& cnW, int& cnH) {
    pw = screenW - 40;
    if (pw > 240) pw = 240;
    ph = 128;
    px = (screenW - pw) / 2;
    py = (screenH - ph) / 2;
    const int margin = 10, gap = 8, btnH = 24;
    cnH = okH = btnH;
    cnY = py + ph - btnH - margin;
    cnX = px + margin;
    cnW = pw - 2 * margin;
    okY = cnY - gap - btnH;
    okX = px + margin;
    okW = pw - 2 * margin;
}

void uiSettingsSetConfirm(SettingsRow r) {
    s_confirmRow = (r == SettingsRow::NONE || confirmTextFor(r)) ? r : SettingsRow::NONE;
}

SettingsRow uiSettingsConfirmRow() { return s_confirmRow; }

// The two drawn buttons only, nothing around them: for the boards that aim a
// cursor, where "outside the panel cancels" is a tap target nobody can see.
// (Upstream SquachWatch v1.42.)
SettingsConfirmTap uiSettingsConfirmButtonAt(int x, int y, int screenW, int screenH) {
    if (s_confirmRow == SettingsRow::NONE) return SettingsConfirmTap::NONE;
    int px, py, pw, ph, okX, okY, okW, okH, cnX, cnY, cnW, cnH;
    settingsConfirmRects(screenW, screenH, px, py, pw, ph, okX, okY, okW, okH, cnX, cnY, cnW, cnH);
    if (x >= okX && x <= okX + okW && y >= okY && y <= okY + okH) return SettingsConfirmTap::CONFIRM;
    if (x >= cnX && x <= cnX + cnW && y >= cnY && y <= cnY + cnH) return SettingsConfirmTap::CANCEL;
    return SettingsConfirmTap::NONE;
}

SettingsConfirmTap uiSettingsHitConfirm(int x, int y, int screenW, int screenH) {
    if (s_confirmRow == SettingsRow::NONE) return SettingsConfirmTap::NONE;
    int px, py, pw, ph, okX, okY, okW, okH, cnX, cnY, cnW, cnH;
    settingsConfirmRects(screenW, screenH, px, py, pw, ph, okX, okY, okW, okH, cnX, cnY, cnW, cnH);
    if (x >= okX && x <= okX + okW && y >= okY && y <= okY + okH) return SettingsConfirmTap::CONFIRM;
    if (x >= cnX && x <= cnX + cnW && y >= cnY && y <= cnY + cnH) return SettingsConfirmTap::CANCEL;
    // A tap anywhere else on the panel is swallowed rather than falling
    // through to the row underneath it, which would be the row you were
    // trying to think about.
    if (x >= px && x <= px + pw && y >= py && y <= py + ph) return SettingsConfirmTap::NONE;
    return SettingsConfirmTap::CANCEL;
}

static void drawSettingsConfirm(TFT_eSPI& t, int w, int h) {
    const ConfirmText* ct = confirmTextFor(s_confirmRow);
    if (!ct) return;
    int px, py, pw, ph, okX, okY, okW, okH, cnX, cnY, cnW, cnH;
    settingsConfirmRects(w, h, px, py, pw, ph, okX, okY, okW, okH, cnX, cnY, cnW, cnH);

    t.fillRoundRect(px, py, pw, ph, 6, Theme::BG);
    t.drawRoundRect(px, py, pw, ph, 6, Theme::RED);

    int tw = Theme::bangersTextWidth(ct->title, Theme::BangersSize::MD);
    if (tw > pw - 16) tw = pw - 16;
    Theme::drawBangersText(t, px + (pw - tw) / 2, py + 8, ct->title, Theme::RED, Theme::BangersSize::MD);

    t.setTextWrap(false);
    t.setTextSize(1);
    t.setTextColor(Theme::WHITE, Theme::BG);
    const char* lines[2] = { ct->line1, ct->line2 };
    for (uint8_t i = 0; i < 2; i++) {
        int lw = t.textWidth(lines[i]);
        t.setCursor(px + (pw - lw) / 2, py + 34 + i * 11);
        t.print(lines[i]);
    }

    Theme::drawButton(t, okX, okY, okW, okH, ct->verb, false);
    Theme::drawButton(t, cnX, cnY, cnW, cnH, "CANCEL", false);
}

void uiSettingsScroll(int delta) {
    g_scroll += delta;
    if (g_scroll < 0) g_scroll = 0;
}

void uiSettingsOpenPage(SettingsPage p) {
    s_page = p;
    // Deliberately NOT resetting g_scroll: each page keeps its own position,
    // so coming back to a page puts you where you left it. That is the whole
    // point of g_scrollFor[] -- see the header.
    uiSettingsSetConfirm(SettingsRow::NONE);
}

SettingsPage uiSettingsCurrentPage() { return s_page; }

void uiSettingsOpenAppearance(bool open) {
    uiSettingsOpenPage(open ? SettingsPage::APPEARANCE : SettingsPage::MAIN);
}

// True when a mode has switched this row off. main.cpp asks so a tap on a
// greyed row says why instead of doing nothing.
bool uiSettingsRowIsOff(SettingsRow r) {
    return Settings::boringMode() && isMuleSkinOnlyRow(r);
}

// ---- the pinned BACK strip ---------------------------------------------------
static void pinnedBackRect(int screenW, int screenH, int& x, int& y, int& w, int& h) {
    x = 0;
    w = screenW;
    h = Theme::pinnedBackH(screenW);
    y = screenH - h;
}

static void drawPinnedBack(TFT_eSPI& t, int screenW, int screenH) {
    int x, y, w, h;
    pinnedBackRect(screenW, screenH, x, y, w, h);
    t.fillRect(x, y, w, h, Theme::BG);
    t.drawFastHLine(x, y, w, Theme::PURPLE);
    t.setTextFont(1);
    t.setTextSize(Theme::compact() ? 1 : Theme::uiMenuTextSize(t));
    t.setTextColor(Theme::CYAN, Theme::BG);
    const char* lbl = (s_page == SettingsPage::MAIN) ? "[ BACK ]" : "[ UP ]";
    t.setCursor(x + (w - t.textWidth(lbl)) / 2, y + (h - t.fontHeight()) / 2);
    t.print(lbl);
}

bool uiSettingsTapPinnedBack(TFT_eSPI& t, int x, int y, int screenW, int screenH) {
    (void)t;
    int bx, by, bw, bh;
    pinnedBackRect(screenW, screenH, bx, by, bw, bh);
    return x >= bx && x < bx + bw && y >= by && y < by + bh;
}

static void drawHeader(TFT_eSPI& t, int w, int y, int hgt, RowGroupId g) {
    // One short word, alone on its row: the easiest thing on the screen to
    // step up, and the thing that vanished most on a 480-wide panel.
    t.setTextSize(Theme::uiTextSize(t, 1));
    t.setTextColor(groupColor(g), Theme::BG);
    t.setCursor(8, y + (hgt - t.fontHeight()) / 2);
    t.print(groupName(g));
}

// `compact` drops the row text from size 2 to size 1. Used in portrait,
// where 240px of width isn't enough for a long label and its value at
// size 2's 12px-per-glyph: "BACKGROUND" ran straight into "MATRIX
// RAIN", and "LOCK BACKGROUND" into its "OFF", with the label drawn
// left-aligned and the value right-aligned into the same pixels. Size 1
// halves glyph width and gives every current row room to spare.
//
// Row *height* deliberately doesn't change with it -- rowH stays keyed
// to size 2 metrics in computeGeom() so tap targets keep their full
// height, and so hit-testing (which shares computeGeom) can't drift
// away from what was drawn.
// Label small on top, value big underneath. That way round on purpose: you
// tap these rows to change the value, so the value is the thing being read,
// and the label is the part you already know.
//
// The label keeps its group colour rather than going grey. This screen draws
// a dimmed animated background behind itself, and a low-contrast label on a
// moving backdrop is the one thing it cannot afford.
//
// `cycles` decides the arrows, and it is not decoration. BACKGROUND cycles
// in place when tapped, so it gets a pair. OUTFIT opens the outfit chooser
// instead, so it gets a single right chevron -- the same grammar the rest of
// the UI uses for "this opens something". Showing a left arrow on a row that
// cannot go left would be a lie told in pixels.
// A solid card behind every option, and a hairline around it.
//
// Rows used to rely on each print() giving its own glyph cells an opaque
// backing, so the live background showed through everywhere between the
// letters. That reads fine over the digital rain and badly over anything
// with big bright shapes -- the synthwave sun and the fire both come
// straight through the gaps in a word.
//
// Filling the row first costs nothing (the dimmed background behind this
// screen already repaints the whole body every frame, so there is no
// erase problem either way) and the 1px edge does the job the old bottom
// hairline was doing, while also closing the row off as an object.
//
// Two pixels short of the row height leaves a gap between neighbours so
// the edges read as separate cards rather than one long grid, and the
// right inset clears the scrollbar at w-4, which draws later and would
// otherwise sit on top of the border.
static void rowPanel(TFT_eSPI& t, int w, int y, int hgt) {
    // The same tile Theme::drawListRowPanel draws: four rows of backdrop
    // between neighbours, inset a row from the top so the text stays centred.
    const int x0 = 3, ww = w - 10, hh = hgt - 4;
    if (ww <= 0 || hh <= 0) return;
    t.fillRect(x0, y + 1, ww, hh, Theme::BG);
    t.drawRect(x0, y + 1, ww, hh, Theme::PURPLE);
}
static void drawTwoLineRow(TFT_eSPI& t, int w, int y, int hgt, const char* label,
                           const char* value, uint16_t labelColor, bool cycles) {
    rowPanel(t, w, y, hgt);
    t.setTextSize(1);
    t.setTextColor(labelColor, Theme::BG);
    t.setCursor(8, y + 2);
    t.print(label);
    const int lineY = y + 2 + t.fontHeight() + 1;

    t.setTextSize(2);
    const int chev = t.textWidth(">");
    const int lo = 8 + chev + 4;
    const int hi = w - 18 - chev - 4;
    const int vw = value ? t.textWidth(value) : 0;
    // Centred between the arrows rather than in the row, so the longest name
    // still cannot slide underneath one of them.
    int vx = lo + ((hi - lo) - vw) / 2;
    if (vx < lo) vx = lo;
    if (value) {
        t.setTextColor(Theme::WHITE, Theme::BG);
        t.setCursor(vx, lineY);
        t.print(value);
    }
    t.setTextColor(Theme::PURPLE, Theme::BG);
    if (cycles) { t.setCursor(8, lineY); t.print("<"); }
    t.setCursor(w - 18 - chev, lineY);
    t.print(">");

    t.setTextSize(1);
}

static void drawRow(TFT_eSPI& t, int w, int y, int hgt, const char* label,
                    const char* value, bool danger, uint16_t labelColor,
                    bool compact) {
    // The full-row fill is back, as a card -- see rowPanel. The glyph-cell
    // backing below stays anyway: it costs nothing now and it is what keeps
    // text crisp if a row is ever drawn without a panel behind it.
    rowPanel(t, w, y, hgt);
    t.setTextSize(compact ? 1 : Theme::uiMenuTextSize(t));
    t.setTextColor(danger ? Theme::RED : labelColor, Theme::BG);
    t.setCursor(8, y + (hgt - t.fontHeight()) / 2);
    // The value is what the row is read for, so when the two would meet --
    // the 240x135 screens: "PUSH ALERTS" ran into "NOT SET", "NIGHT POWER"
    // into "DARK+WIFI" -- the label gives way: cut short with a dot, a gap
    // of 6 px kept before the value.
    const int room = value ? (w - 18 - t.textWidth(value)) - 6 - 8 : w;
    if (label && t.textWidth(label) > room) {
        char cut[32];
        size_t n = strlen(label);
        if (n >= sizeof cut) n = sizeof cut - 1;
        memcpy(cut, label, n);
        cut[n] = '\0';
        while (n > 1) {
            cut[--n] = '\0';
            while (n > 1 && cut[n - 1] == ' ') cut[--n] = '\0';
            cut[n] = '.'; cut[n + 1] = '\0';
            if (t.textWidth(cut) <= room) break;
            cut[n] = '\0';
        }
        t.print(cut);
    } else {
        t.print(label);
    }
    if (value) {
        t.setTextColor(Theme::WHITE, Theme::BG);
        int vw = t.textWidth(value);
        // 18px, not 8px, reserved on the right -- leaves room for the
        // scroll indicator without it overlapping right-aligned value
        // text.
        t.setCursor(w - 18 - vw, y + (hgt - t.fontHeight()) / 2);
        t.print(value);
    }
}

// ---- the stepper row ----------------------------------------------------------
// BRIGHT: a percent between a real - and a real + button, at the row's
// right-hand end where a value sits. It used to be "BRIGHT -  +" in the label
// with the row split down the middle, which meant a thumb landing anywhere on
// it moved the value; now only the buttons do. The draw and the hit test both
// go through stepperLayout(), so the buttons are exactly where they look.
static bool isStepperRow(SettingsRow r) { return r == SettingsRow::BRIGHTNESS; }
static const char* stepperValue(char* buf, size_t n) {
    snprintf(buf, n, "%u%%", (unsigned)(Settings::brightness() * 100 / 255));
    return buf;
}
// The + against the right margin, the value before it, the - before that.
// Buttons nearly the row's height: finger-sized on every panel.
static void stepperLayout(TFT_eSPI& t, int w, int y, int hgt, bool compact, const char* value,
                          int& minusX, int& plusX, int& valX, int& bw, int& bh, int& by) {
    t.setTextSize(compact ? 1 : Theme::uiMenuTextSize(t));
    const int vw = t.textWidth(value);
    bh = hgt - 4;
    bw = bh + 10;
    by = y + (hgt - bh) / 2;
    plusX  = w - 18 - bw;
    valX   = plusX - 8 - vw;
    minusX = valX - 8 - bw;
}
static void drawStepperRow(TFT_eSPI& t, int w, int y, int hgt, const char* label, const char* value,
                           uint16_t labelColor, bool compact) {
    drawRow(t, w, y, hgt, label, nullptr, false, labelColor, compact);
    int mx, px, vx, bw, bh, by;
    stepperLayout(t, w, y, hgt, compact, value, mx, px, vx, bw, bh, by);
    t.setTextColor(Theme::WHITE, Theme::BG);
    t.setCursor(vx, y + (hgt - t.fontHeight()) / 2);
    t.print(value);
    Theme::drawWin95Button(t, mx, by, bw, bh, "-", false);
    Theme::drawWin95Button(t, px, by, bw, bh, "+", false);
    t.setTextSize(1);
}

// Fills in what a row actually shows. valBuf is scratch space for
// rows that need to format a number — only valid for the duration of
// the caller's own loop iteration, not held onto afterward.
static void rowContent(SettingsRow r, const DetectionEngine& eng, char* valBuf, size_t valBufN,
                       const char*& label, const char*& value, bool& danger) {
    danger = false;
    value  = nullptr;
    switch (r) {
        case SettingsRow::THEME:
            label = "THEME"; value = Theme::kPalettes[Settings::paletteIndex()].name;
            break;
        case SettingsRow::SYSTEM:
            label = "SYSTEM"; value = OtaCore::availableVersion()[0] ? "UPDATE >" : ">";
            break;
        // The tracking rows. Their whole reason to exist is naming the thing,
        // so the value is the target's own label rather than a state word.
        case SettingsRow::WATCH_TARGET:
            label = "WATCHING"; value = s_watchLabel;
            break;
        case SettingsRow::HUNT_TARGET:
            label = "HUNTING"; value = s_huntLabel;
            break;
        case SettingsRow::BACKGROUND:
            label = "BACKGROUND"; value = Settings::backgroundName(Settings::background());
            break;
        case SettingsRow::BACKGROUND_LOCK:
            label = "LOCK BACKGROUND"; value = Settings::backgroundLocked() ? "ON" : "OFF";
            break;
        case SettingsRow::BRIGHTNESS:
            label = "BRIGHT"; value = stepperValue(valBuf, valBufN);
            break;
        case SettingsRow::NIGHT_MODE:
            label = "NIGHT DIM"; value = NightMode::label(Settings::nightMode());
            break;
        case SettingsRow::NIGHT_POWER:
            label = "NIGHT POWER"; value = NightMode::powerLabel(Settings::nightPower());
            break;
        case SettingsRow::INVERT:
            label = "INVERT COLORS"; value = Settings::inverted() ? "ON" : "OFF";
            break;
        case SettingsRow::RGB_SWAP:
            label = "COLOR ORDER"; value = Settings::rgbSwapped() ? "SWAPPED" : "NORMAL";
            break;
        case SettingsRow::ROTATION_LOCK:
            label = "ROTATION LOCK"; value = Settings::rotationLocked() ? "ON" : "OFF";
            break;
        case SettingsRow::BORING_MODE:
            // The BORING MODE switch, renamed: the same NVS key, so a board
            // that had BORING MODE on wakes up in TERMINAL MODE. (Upstream v1.43.)
            label = "TERMINAL MODE"; value = Settings::boringMode() ? "ON" : "OFF";
            break;
        case SettingsRow::CONFIDENCE:
            label = "ALERT FILTER"; value = Settings::minConfidenceLabel();
            break;
        case SettingsRow::AUTO_QUIET:
            label = "AUTO SNOOZE"; value = Settings::autoQuietLabel();
            break;
#if SQW_HAS_BUZZER
        case SettingsRow::BUZZER:
            // NEW ONLY rather than ON: the value says what the switch does,
            // the way AT BOOT and AFTER 5 do, so nobody expects a beep per
            // alert. The rules are in crowpanel7_buzzer.h.
            label = "BUZZER"; value = Settings::buzzerOn() ? "NEW ONLY" : "OFF";
            break;
#endif
#if SQW_WIFI_5G
        case SettingsRow::WIFI_BANDS:
            // Short values: the label and its value share 240px in portrait
            // at size 2, the squeeze TYPE FILTER below is named for.
            label = "WIFI BANDS"; value = Settings::wifi5() ? "2.4+5" : "2.4";
            break;
#endif
        case SettingsRow::DETECTION_FILTER:
            // "DETECTION FILTER" (the row's own screen title, no width
            // constraint there) overlaps its own "14/14" value in
            // portrait's 240px width at this row's size-2 text --
            // confirmed with the emulator before ever touching
            // hardware. Shortened here only; the destination screen
            // keeps the full name in its title bar.
            label = "TYPE FILTER";
            snprintf(valBuf, valBufN, "%u/%u", (unsigned)Settings::enabledTypeCount(),
                     (unsigned)Settings::filterTypeCount());
            value = valBuf;
            break;
#if defined(SENSE_CYD_APP)
        case SettingsRow::SENSING:
            label = "HUMAN SENSING"; value = ">";   // opens the screen
            break;
        case SettingsRow::SENSE_ARM:
            label = "SENSE ARM"; value = SenseMotion::armLabel(Settings::senseArm());
            break;
#endif
        case SettingsRow::MY_ALERTS:
            label = "MY ALERTS";
            snprintf(valBuf, valBufN, "%u", (unsigned)MyAlerts::count());
            value = valBuf;
            break;
        case SettingsRow::IGNORED_DEVICES:
            // "IGNORED DEVICES" is the destination screen's title; the row
            // itself is shortened for the same reason TYPE FILTER above is
            // -- the full name collides with its own value on the 240px
            // portrait rotation at this row's size-2 text.
            label = "IGNORED";
            snprintf(valBuf, valBufN, "%u", (unsigned)IgnoreList::count());
            value = valBuf;
            break;
#if defined(FREENOVE_S3) || defined(FREENOVE_S3_35) || defined(MARAUDER_V8) || defined(TDECK_PLUS) || defined(WS_C5_35) || defined(E32R28T) || defined(MEOWKIT)
        case SettingsRow::BOARD_BATTERY:
            label = "BATTERY"; boardBatteryLine(valBuf, valBufN); value = valBuf;
            break;
#endif
#if defined(TWATCH_S3)
        case SettingsRow::WATCH_BATTERY:
            label = "BATTERY"; twatchBatteryLine(valBuf, valBufN); value = valBuf;
            break;
        case SettingsRow::WATCH_RADIO:
            label = "RADIOS"; value = Settings::radioDutyName(Settings::radioDutyRaw());
            break;
        case SettingsRow::WATCH_LISTEN:
            label = "BLE LISTEN"; snprintf(valBuf, valBufN, "%u%%", (unsigned)Settings::bleListenRaw()); value = valBuf;
            break;
        case SettingsRow::WATCH_IDLE_CPU:
            label = "SLEEP CPU"; snprintf(valBuf, valBufN, "%u MHz", (unsigned)Settings::idleCpuMhzRaw()); value = valBuf;
            break;
        case SettingsRow::WATCH_BUZZ:
            label = "BUZZ"; value = Settings::buzzModeName();
            break;
        case SettingsRow::WATCH_SETTINGS:
            label = "WATCH SETTINGS"; value = ">";
            break;
        case SettingsRow::WATCH_TEMP:
            label = "CHIP TEMP"; snprintf(valBuf, valBufN, "%d C", twatchChipC()); value = valBuf;
            break;
        case SettingsRow::WATCH_WARDRIVE: {
            // OFF, or what it is doing: finding the GPS, waiting for a fix, or
            // logging, with how many sightings are kept.
            label = "WARDRIVE";
            const uint8_t g = twatchGpsState();
            if (!Wardrive::enabled())  value = "OFF";
            else if (g == 4)           value = "GPS RESTING";
            else if (g <= 1)           value = "GPS STARTING";
            else if (g == 2)           value = "NO FIX YET";
            else { snprintf(valBuf, valBufN, "ON  %lu", (unsigned long)Wardrive::count()); value = valBuf; }
            break;
        }
        case SettingsRow::WATCH_QUIET_TAGS:
            label = "TAGS + RINGS"; value = Settings::quietTrackers() ? "LOG ONLY" : "ALERT";
            break;
#if MULESKIN_LORA
        case SettingsRow::WATCH_LORA:
            label = "LORA"; value = Settings::loraListenName();
            break;
        case SettingsRow::WATCH_LORA_CHATS: {
            label = "LORA CHATS";
            const uint16_t u = uiLoraChatUnread();
            if (u) { snprintf(valBuf, valBufN, "%u NEW", (unsigned)u); value = valBuf; }
            else value = "OPEN";
            break;
        }
#endif
#endif
        case SettingsRow::PRIVACY:
            label = "PRIVACY MODE"; value = Settings::privacyMode() ? "ON" : "OFF";
            break;
#if defined(CYD_GPS)
        case SettingsRow::WARDRIVE_PAGE:
        case SettingsRow::WATCH_WARDRIVE:
            // OFF, or what stands between it and a row, or the rows written.
            // The same on the main list's row, which opens the page, and on
            // the page's own switch.
            label = "WARDRIVE";
            switch (Wardrive::sdState(millis())) {
                case Wardrive::SdState::OFF:             value = "OFF"; break;
                case Wardrive::SdState::NO_CARD:         value = "NO CARD"; break;
                case Wardrive::SdState::LOW_MEMORY:      value = "LOW MEMORY"; break;
                case Wardrive::SdState::WAITING_FOR_FIX: value = "WAITING FOR FIX"; break;
                case Wardrive::SdState::LOGGING:
                    snprintf(valBuf, valBufN, "ON  %lu", (unsigned long)Wardrive::written());
                    value = valBuf;
                    break;
            }
            break;
        // ---- the WARDRIVE page ----------------------------------------------
        case SettingsRow::WD_GPS: {
            label = "GPS";
            const Gnss::Fix& f = Gnss::fix();
            const uint32_t nowMs = millis();
            if (Gnss::faked())               value = "BENCH FIX";
            else if (Gnss::fresh(nowMs))     { snprintf(valBuf, valBufN, "FIX  %u SATS", (unsigned)f.used); value = valBuf; }
            else if (Gnss::good() == 0)      value = "NO GPS HEARD";
            else { snprintf(valBuf, valBufN, "SEARCHING  %u IN VIEW", (unsigned)Gnss::sky().view); value = valBuf; }
            break;
        }
        case SettingsRow::WD_COUNT:
            label = "THIS DRIVE";
            snprintf(valBuf, valBufN, "%lu WIFI  %lu BT", (unsigned long)Wardrive::writtenWifi(),
                     (unsigned long)Wardrive::writtenBle());
            value = valBuf;
            break;
        case SettingsRow::WD_KEPT: {
            // The file this drive writes to, without its leading slash, and
            // how many finished ones wait for WiGLE.
            label = "FILE";
            const char* fn = Wardrive::sdFileName();
            const uint16_t w = Wardrive::sdWaitingCount();
            if (*fn) snprintf(valBuf, valBufN, "%s%s", fn[0] == '/' ? fn + 1 : fn, w ? " +" : "");
            else if (w) snprintf(valBuf, valBufN, "%u WAITING", (unsigned)w);
            else snprintf(valBuf, valBufN, "NONE YET");
            value = valBuf;
            break;
        }
#if SQW_WIGLE_UPLOAD
        case SettingsRow::WD_UPLOAD:
            label = WigleUp::busy() ? "UPLOADING" : "UPLOAD NOW";
            value = WigleUp::status(valBuf, valBufN);
            break;
        case SettingsRow::WD_AUTO:
            label = "AUTO UPLOAD"; value = WigleUp::autoOn() ? "AT HOME" : "OFF";
            break;
        case SettingsRow::WD_KEY:
            label = "WIGLE KEY";
            if (WigleUp::hasKey()) value = WigleUp::keyName()[0] ? WigleUp::keyName() : "SET";
            else value = "NOT SET";
            break;
        case SettingsRow::WD_LAST: {
            label = "LAST UPLOAD";
            const uint32_t at = WigleUp::lastEpoch();
            if (!at) value = "NEVER";
            else {
                const uint32_t now = Clock::isSet() ? Clock::nowEpoch() : 0;
                const uint32_t ago = now > at ? now - at : 0;
                if (!now)               snprintf(valBuf, valBufN, "%lu ROWS", (unsigned long)WigleUp::lastRows());
                else if (ago < 3600)    snprintf(valBuf, valBufN, "%lu ROWS, %lum AGO", (unsigned long)WigleUp::lastRows(), (unsigned long)(ago / 60));
                else if (ago < 86400)   snprintf(valBuf, valBufN, "%lu ROWS, %luh AGO", (unsigned long)WigleUp::lastRows(), (unsigned long)(ago / 3600));
                else                    snprintf(valBuf, valBufN, "%lu ROWS, %lud AGO", (unsigned long)WigleUp::lastRows(), (unsigned long)(ago / 86400));
                value = valBuf;
            }
            break;
        }
#else
        case SettingsRow::WD_WEB:
            label = "TO WIGLE"; value = "FROM THE FLASHER";
            break;
#endif
#endif
        case SettingsRow::CHARGE_MODE:
            label = "CHARGE MODE"; value = "START";
            break;
        case SettingsRow::LAST_RUN: {
            // The boot before this one: how long it ran before it stopped.
            label = "LAST RUN";
            uint16_t b[2], m[2];
            const uint8_t n = Settings::runHistory(b, m, 2);
            if (n < 2) value = "--";
            else { snprintf(valBuf, valBufN, "%uh %02um", (unsigned)(m[1] / 60), (unsigned)(m[1] % 60)); value = valBuf; }
            break;
        }
        case SettingsRow::POWER_SAVER:
            label = "POWER SAVER"; value = Settings::powerSaver() ? "ON" : "OFF";
            break;
        case SettingsRow::STATUS_LIGHT:
            label = "STATUS LIGHT"; value = Settings::lightOn() ? "ON" : "OFF";
            break;
        case SettingsRow::SECURITY:
            label = "SECURITY"; value = Security::enabled() ? "PIN ON" : "OFF";
            break;
        case SettingsRow::CALIBRATE:
#if defined(TAB5)
            label = "SCREEN CHECK";
#else
            label = "CALIBRATE TOUCH";
#endif
            break;
        case SettingsRow::CHECK_COLORS:
            label = "CHECK COLORS";
            break;
        case SettingsRow::DIAGNOSTICS:
            label = "DIAGNOSTICS";
            break;
        case SettingsRow::UPDATE_FIRMWARE:
            // The row names the newer version when one is known, so the boot
            // check and a member's hello have somewhere to point.
            label = "UPDATE FIRMWARE";
            if (OtaCore::availableVersion()[0]) { snprintf(valBuf, valBufN, "v%s >", OtaCore::availableVersion()); value = valBuf; }
            else value = ">";
            break;
        case SettingsRow::UPDATE_CHECK:
            label = "UPDATE CHECK"; value = Settings::updateCheck() ? "AT BOOT" : "OFF";
            break;
        case SettingsRow::WIFI_NETWORKS:
            label = "WIFI NETWORKS";
            if (OtaWifi::savedCount()) { snprintf(valBuf, valBufN, "%u SAVED >", (unsigned)OtaWifi::savedCount()); value = valBuf; }
            else value = "NONE >";
            break;
        case SettingsRow::AUTO_UPDATE:
            // AFTER 3 DAYS for every board; EARLY for the one you test on.
            label = "AUTO UPDATE";
            value = Settings::autoUpdateMode() == 2 ? "EARLY" : Settings::autoUpdateMode() == 1 ? "AFTER 3 DAYS" : "OFF";
            break;
        case SettingsRow::PUSH_ALERTS:
            // NOT SET until the flasher page (or PUSH URL) gives it a topic.
            label = "PUSH ALERTS";
            value = !Settings::pushUrl()[0] ? "NOT SET" : Settings::pushOn() ? "ON" : "OFF";
            break;
        case SettingsRow::PUSH_WHAT:
            label = "PUSH WHAT";
            value = Settings::pushWhat() == 0 ? "WITH YOU" : Settings::pushWhat() == 2 ? "ALL"
                  : Settings::pushWhat() == 3 ? "CHOSEN" : "IMPORTANT";
            break;
        case SettingsRow::PUSH_NIGHT:
            // Through NIGHT DIM's hours (11 PM-5 AM without them).
            label = "PUSH AT NIGHT"; value = Settings::pushNightWithYou() ? "WITH YOU" : "AS SET";
            // Its own hours, when the web flasher set some: "WITH YOU 22-6".
            if (Settings::pushQuietStart() <= 23) {
                static char nv[24];
                snprintf(nv, sizeof nv, "%s %u-%u", value, (unsigned)Settings::pushQuietStart(), (unsigned)Settings::pushQuietEnd());
                value = nv;
            }
            break;
        case SettingsRow::PUSH_HOME:
            // While the network marked USE in WIFI NETWORKS is in view.
            label = "PUSH AT HOME";
            value = Settings::pushHome() == 2 ? "WITH YOU" : Settings::pushHome() == 1 ? "IMPORTANT" : "AS SET";
            break;
        case SettingsRow::PUSH_DAILY:
            label = "DAILY SUMMARY"; value = Settings::pushSummary() ? "8 PM" : "OFF";
            break;
        case SettingsRow::UPDATE_CHANNEL:
            label = "UPDATES"; value = Settings::labChannel() ? "LAB" : "STABLE";
            break;
        case SettingsRow::AUTO_TIME:
            label = "AUTO TIME"; value = Settings::autoTime() ? "DAILY" : "OFF";
            break;
        case SettingsRow::TIME_ZONE:
            // Two arrows like BRIGHT's minus and plus: the left half of the
            // row steps west, the right half east, so going one past your
            // zone is one tap back rather than a lap of the world.
            label = "ZONE <  >"; value = Settings::timeZoneName();
            break;
        case SettingsRow::REPLAY_INTRO:
            label = "REPLAY INTRO";
            break;
        case SettingsRow::SHOW_OFF:
            label = "SHOW OFF";
            break;
        case SettingsRow::SHADES_COLOR:
            label = "SHADES COLOR"; value = MuleSkin::shadesColorName();
            break;
        // "SIZE" rather than "MULESKIN SIZE": this row is already under the
        // MULESKIN heading, and the longer label plus "MEDIUM" overruns a
        // 240px portrait row by two pixels at text size 2.
        case SettingsRow::MULESKIN_SIZE:
            label = "SIZE"; value = Settings::muleskinSizeLabel();
            break;
        case SettingsRow::OUTFIT:
            label = "OUTFIT";
            snprintf(valBuf, valBufN, "%s (%u/%u)", MuleSkin::outfitName(),
                     (unsigned)MuleSkin::unlockedOutfitCount(), (unsigned)MuleSkin::outfitCount());
            value = valBuf;
            break;
        case SettingsRow::PET:
            label = "PET";
            value = MuleSkin::petName();
            break;
        case SettingsRow::BANTER:
            label = "BANTER";
            value = Settings::banterName();
            break;
        case SettingsRow::VIEW_DIARY:
            label = "MULESKIN'S DIARY";
            break;
        case SettingsRow::DEX: {
            label = "MULESKIN-DEX";
            static char dexVal[12];
            snprintf(dexVal, sizeof dexVal, "%u/%u >", (unsigned)s_dexCaught, (unsigned)Dex::ENTRIES);
            value = dexVal;
            break;
        }
        case SettingsRow::RESET_STATS:
            label = "RESET STATS";
            snprintf(valBuf, valBufN, "%lu total", (unsigned long)eng.lifetimeTotal());
            value = valBuf;
            danger = true;
            break;
        case SettingsRow::APPEARANCE:
            label = "APPEARANCE"; value = ">";
            break;
        case SettingsRow::AURA:
            label = "AURA"; value = Settings::auraShown() ? "LIT" : "OUT";
            break;
        case SettingsRow::BACK:
            label = "< BACK";
            break;
        default:
            label = "?";
            break;
    }
}

void uiSettingsTick(TFT_eSPI& t, uint32_t now, const DetectionEngine& eng) {
    int w = t.width(), h = t.height();

    // buildDisplayList() has no engine of its own and is called by the hit test
    // too, so the answer is cached here once a frame. Same pattern ui_clear.cpp
    // uses for the crowd's tap targets.
    s_hasWatch = eng.watchKind() != DetectionEngine::WatchKind::NONE;
    s_hasHunt  = eng.huntKind()  != DetectionEngine::WatchKind::NONE;
    s_dexCaught = uiDexCaught(eng);
    char pv[40];
    if (s_hasWatch) { strncpy(s_watchLabel, Privacy::name(eng.watchLabel(), pv, sizeof pv), sizeof(s_watchLabel) - 1); s_watchLabel[sizeof(s_watchLabel) - 1] = 0; }
    if (s_hasHunt)  { strncpy(s_huntLabel,  Privacy::name(eng.huntLabel(),  pv, sizeof pv), sizeof(s_huntLabel)  - 1); s_huntLabel[sizeof(s_huntLabel)  - 1] = 0; }

    int top, bodyBottom, rowH, headerH, tallH;
    computeGeom(t, h, top, bodyBottom, rowH, headerH, tallH);

    // Whatever background style CLEAR is showing, drawn at reduced
    // strength behind this screen's own rows -- see
    // Theme::dimPaletteForOverlay()'s comment for how (temporarily
    // blending the shared palette toward BG, not per-pixel alpha,
    // which TFT_eSPI can't do cheaply). 179/256 =~ 70% toward BG, i.e.
    // the effect reads at roughly 30% of its normal strength.
    Theme::Palette saved = Theme::dimPaletteForOverlay(179);
        // The background starts at the TOP OF THE SCREEN, not at the body's own
    // top. Those first sixteen rows used to be the title bar's; nothing owns
    // them now except the two corner buttons, which draw their own opaque
    // boxes over whatever is behind them. Leaving the animation to start
    // below them left a flat dead strip across the top of this screen --
    // the same relic CLEAR had, and the same fix.
    //
    // Only the BACKGROUND moves. Everything else on this screen still
    // begins where it did, so no content shifts.
    const int bgTop = 0;
// RADAR is the only background left (BLACK in boring mode); a retired
    // value still saved on a board loads as RADAR -- see Settings::load().
    if (Settings::background() == Settings::Background::BLACK) t.fillRect(0, bgTop, t.width(), bodyBottom - bgTop, Theme::BG);
    else Theme::drawRadarBackground(t, now, bgTop, bodyBottom);
    Theme::restorePalette(saved);

    const char* pageTitle = ">> SETTINGS <<";
    if (s_page == SettingsPage::APPEARANCE) pageTitle = ">> APPEARANCE <<";
    else if (s_page == SettingsPage::SYSTEM) pageTitle = ">> SYSTEM <<";
    else if (s_page == SettingsPage::WATCH)  pageTitle = ">> WATCH SETTINGS <<";
    else if (s_page == SettingsPage::WARDRIVE) pageTitle = ">> WARDRIVE <<";
    Theme::drawTitleBar(t, pageTitle);

    // +6, not +4: four group headers plus the two tracking rows.
    DisplayItem items[LIST_MAX_N + 7];
    uint8_t n = buildDisplayList(items);
    // Clamped here rather than in uiSettingsScroll(): row heights come from
    // live font metrics, which that function has no display to ask.
    { const int m = maxScroll(items, n, top, bodyBottom, rowH, headerH, tallH);
      if (g_scroll > m) g_scroll = m; }

    int y = top;
    int idx = g_scroll;
    int visibleCount = 0;
    while (idx < n) {
        int itemH = itemHeight(items[idx], rowH, headerH, tallH);
        if (y + itemH > bodyBottom) break;
        if (items[idx].isHeader) {
            drawHeader(t, w, y, itemH, items[idx].group);
        } else {
            char valBuf[24];
            const char* label;
            const char* value;
            bool danger;
            rowContent(items[idx].row, eng, valBuf, sizeof(valBuf), label, value, danger);
            // Switched off by boring mode: greyed, with the reason where the
            // value goes, rather than gone. See isMuleSkinOnlyRow().
            const bool off = Settings::boringMode() && isMuleSkinOnlyRow(items[idx].row);
            if (off) {
                drawRow(t, w, y, itemH, label, "terminal", false, Theme::W95_SHADOW, h > w);
            } else if (isTwoLineRow(items[idx].row)) {
                drawTwoLineRow(t, w, y, itemH, label, value, groupColor(items[idx].group),
                               items[idx].row == SettingsRow::BACKGROUND);
            } else if (isStepperRow(items[idx].row)) {
                drawStepperRow(t, w, y, itemH, label, value, groupColor(items[idx].group), h > w);
            } else {
                drawRow(t, w, y, itemH, label, value, danger, groupColor(items[idx].group),
                        h > w);
            }
        }
        y += itemH;
        idx++;
        visibleCount++;
    }

    Theme::drawScrollbar(t, w - 4, top, bodyBottom - top, n, visibleCount, g_scroll);

    // The way out, always on screen. Drawn before the panels so a confirm or
    // an explanation sits over it rather than under.
    drawPinnedBack(t, w, h);

    // Over the top of everything, so the list is still visible around it and
    // it is obvious which screen you are being asked about.
    drawSettingsConfirm(t, w, h);
}

SettingsRow uiSettingsHitTest(TFT_eSPI& t, int x, int y, int screenW, int screenH) {
    (void)x; (void)screenW;
    int top, bodyBottom, rowH, headerH, tallH;
    computeGeom(t, screenH, top, bodyBottom, rowH, headerH, tallH);

    DisplayItem items[LIST_MAX_N + 7];
    uint8_t n = buildDisplayList(items);
    // Same clamp the draw applies, so a tap can never be tested against a
    // scroll position the screen is not actually showing.
    { const int m = maxScroll(items, n, top, bodyBottom, rowH, headerH, tallH);
      if (g_scroll > m) g_scroll = m; }

    int cy = top;
    int idx = g_scroll;
    while (idx < n) {
        int itemH = itemHeight(items[idx], rowH, headerH, tallH);
        if (cy + itemH > bodyBottom) break;
        if (y >= cy && y < cy + itemH) {
            return items[idx].isHeader ? SettingsRow::NONE : items[idx].row;
        }
        cy += itemH;
        idx++;
    }
    return SettingsRow::NONE;
}

int uiSettingsStepHit(TFT_eSPI& t, int x, int y, int screenW, int screenH) {
    int top, bodyBottom, rowH, headerH, tallH;
    computeGeom(t, screenH, top, bodyBottom, rowH, headerH, tallH);
    DisplayItem items[LIST_MAX_N + 7];
    uint8_t n = buildDisplayList(items);
    { const int m = maxScroll(items, n, top, bodyBottom, rowH, headerH, tallH);
      if (g_scroll > m) g_scroll = m; }
    int cy = top;
    int idx = g_scroll;
    while (idx < n) {
        const int itemH = itemHeight(items[idx], rowH, headerH, tallH);
        if (cy + itemH > bodyBottom) break;
        if (y >= cy && y < cy + itemH) {
            if (items[idx].isHeader || !isStepperRow(items[idx].row)) return 0;
            char valBuf[24];
            const char* value = stepperValue(valBuf, sizeof valBuf);
            int mx, px, vx, bw, bh, by;
            stepperLayout(t, screenW, cy, itemH, screenH > screenW, value, mx, px, vx, bw, bh, by);
            t.setTextSize(1);
            // A few pixels of slack either side: a near miss should count.
            if (x >= mx - 4 && x < mx + bw + 4) return -1;
            if (x >= px - 4 && x < px + bw + 4) return 1;
            return 0;
        }
        cy += itemH;
        idx++;
    }
    return 0;
}
