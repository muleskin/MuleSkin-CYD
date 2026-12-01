// MuleSkin-CYD — drawing the MORE INFO card. See include/info_card.h.
//
// Upstream SquachWatch v1.51.0's card ("COLOURED BY KIND"), with its layout
// and sizes, in MuleSkin's window: the old panel's purple rounded frame
// around it and MuleSkin's own buttons under it. The names and tile numbers
// are MuleSkin's headline face (Orbitron, include/bangers_font.h), not
// Bangers, drawn steady -- no glitch bursts on text you are reading.
#include "info_card.h"
#include "theme.h"
#include <Arduino.h>
#include <string.h>

namespace InfoCard {

static Card     s_card;
static uint32_t s_fedAt = 0;
static uint8_t  s_page = 0, s_pages = 1;
static const char* s_lastName = nullptr;

// Where the last draw put the buttons, for the tap and the key cursor.
struct Rect { int16_t x, y, w, h; bool in(int px, int py) const { return w > 0 && px >= x && px < x + w && py >= y && py < y + h; } };
static Rect s_back, s_more, s_got;

void feed(const Card& c, uint32_t now) {
    // A different card, or one opened again after a pause: page one.
    if (c.name != s_lastName || now - s_fedAt > 500) s_page = 0;
    s_lastName = c.name;
    s_card = c;
    s_fedAt = now ? now : 1;
}
bool fresh(uint32_t now) { return s_fedAt && now - s_fedAt < 500; }

// ---- sizes per panel (upstream's picks) ------------------------------------
// The headline face's capitals: where they start below the y it is drawn at,
// and how tall they are (gen_headline_font.py prints both).
static int capTop(Theme::BangersSize s) { return s == Theme::BangersSize::LG ? 9 : s == Theme::BangersSize::MD ? 8 : 0; }
static int capH(Theme::BangersSize s)   { return s == Theme::BangersSize::LG ? 19 : s == Theme::BangersSize::MD ? 16 : 12; }

struct Size {
    Theme::BangersSize name;   // the banner's name
    uint8_t bodyFont, bodyLh;  // description and TIP: GLCD 6x8 (10 px rows) or font 2 (16)
    int8_t  tileH, btnH;
};
static Size sizeFor(int w, int h) {
    if (w >= 400 || h >= 400) return { Theme::BangersSize::LG, 2, 17, 30, 32 };   // 3.5in and up
    if (h > w)                return { Theme::BangersSize::MD, 2, 16, 24, 26 };   // 2.8in upright
    return                           { Theme::BangersSize::SM, 1, 10, 24, 24 };   // 2.8in, T-Deck, watch
}

// The card's box: the whole panel up to the 3.5in's, centred past that (the
// Tab5's 640x360 frame, the CrowPanel's 800x480), as the old panel centred.
static void boxFor(int w, int h, int& x, int& y, int& bw, int& bh) {
    bw = w > 480 ? 480 : w;
    bh = h > 320 ? 320 : h;
    x = (w - bw) / 2;
    y = (h - bh) / 2;
}

// The pill's three states, in colours that read on every banner.
static const uint16_t PILL_C[3] = { 0xFCCD, 0xFE89, 0x37F3 };   // #ff9a6a, #ffd04a, #33ff99
static const char*    PILL_W[3] = { "MAYBE", "LIKELY", "SURE" };

static void font(TFT_eSPI& t, uint8_t f) { t.setTextFont(f); t.setTextSize(1); }

// The pill: black, rounded, the word and three dots. Returns its width.
static int pillWidth(TFT_eSPI& t, uint8_t conf) {
    font(t, 1);
    return 6 + t.textWidth(PILL_W[conf]) + 4 + 3 * 7 + 4;
}
static void drawPill(TFT_eSPI& t, int x, int y, uint8_t conf) {
    const int pw = pillWidth(t, conf), ph = 14;
    t.fillRoundRect(x, y, pw, ph, 7, TFT_BLACK);
    font(t, 1);
    t.setTextColor(PILL_C[conf]);
    t.setCursor(x + 6, y + 3);
    t.print(PILL_W[conf]);
    int dx = x + 6 + t.textWidth(PILL_W[conf]) + 6;
    for (int i = 0; i < 3; i++, dx += 7) {
        if (i <= conf) t.fillCircle(dx, y + 7, 2, PILL_C[conf]);
        else           t.drawCircle(dx, y + 7, 2, PILL_C[conf]);
    }
}

// The name, as the face has it: capitals, no underscores; LG/MD step down to
// a size that fits, and SM drops letters off the end if even that is too wide.
static Theme::BangersSize fitName(char* name, Theme::BangersSize want, int room) {
    Theme::BangersSize sz = want;
    for (;;) {
        if (Theme::bangersTextWidth(name, sz) <= room) return sz;
        if (sz == Theme::BangersSize::LG) sz = Theme::BangersSize::MD;
        else if (sz == Theme::BangersSize::MD) sz = Theme::BangersSize::SM;
        else break;
    }
    size_t n = strlen(name);
    while (n > 1 && Theme::bangersTextWidth(name, sz) > room) name[--n] = 0;
    return sz;
}

// Word wrap into s_rows. With per > 0 the last line of every page is kept to
// shortW, so the MORE n/m label sits beside it, not on top of it. 24 rows of
// 64 is the longest paragraph (about 600 characters) at the narrowest card.
static const uint8_t ROWS = 24;
static char s_rows[ROWS][64];
static uint8_t wrap(TFT_eSPI& t, const char* text, int w, uint8_t maxRows, int per = 0, int shortW = 0) {
    char buf[768];
    strncpy(buf, text ? text : "", sizeof buf - 1);
    buf[sizeof buf - 1] = 0;
    if (maxRows > ROWS) maxRows = ROWS;
    uint8_t n = 0;
    char line[64] = "";
    for (char* word = strtok(buf, " \n"); word; word = strtok(nullptr, " \n")) {
        char trial[64];
        snprintf(trial, sizeof trial, line[0] ? "%s %s" : "%s%s", line, word);
        const int maxW = (per > 0 && n % per == per - 1) ? shortW : w;
        if (line[0] && (t.textWidth(trial) > maxW || strlen(trial) >= sizeof line - 1)) {
            if (n >= maxRows - 1) break;
            strcpy(s_rows[n++], line);
            snprintf(line, sizeof line, "%s", word);
        } else {
            strcpy(line, trial);
        }
    }
    if (line[0] && n < maxRows) strcpy(s_rows[n++], line);
    return n;
}

// Everything inside the frame but the buttons, in the box given.
static void drawBody(TFT_eSPI& t, int cx, int cy, int cw, int ch, const Size& S) {
    const Card& c = s_card;
    const uint16_t A = c.kindA, B = c.kindB;
    t.setTextWrap(false);
    const int ix = cx + 5, iw = cw - 10;

    // The banner: a left-to-right blend of the kind's two colours, the way
    // MuleSkin's title bars blend purple into cyan.
    const int bannerH = capH(S.name) + 10;
    for (int x = cx; x < cx + cw; x++) {
        const uint16_t col = Theme::blend(A, B, (uint16_t)((x - cx) * 256 / (cw > 1 ? cw - 1 : 1)));
        t.drawFastVLine(x, cy, bannerH, col);
    }
    const uint8_t conf = c.conf > 2 ? 2 : c.conf;
    const int pw = pillWidth(t, conf);
    drawPill(t, cx + cw - pw - 5, cy + (bannerH - 14) / 2, conf);
    char name[40];
    snprintf(name, sizeof name, "%s", c.name ? c.name : "");
    for (char* p = name; *p; p++) { if (*p == '_') *p = ' '; else if (*p >= 'a' && *p <= 'z') *p -= 32; }
    const Theme::BangersSize nsz = fitName(name, S.name, iw - pw - 8);
    Theme::drawBangersSteady(t, ix, cy + (bannerH - capH(nsz)) / 2 - capTop(nsz), name, TFT_BLACK, nsz);
    int y = cy + bannerH + 4;

    // The headline (font 2, up to two lines), then WHY.
    font(t, 2);
    uint8_t n = wrap(t, c.head, iw, 2);
    t.setTextColor(Theme::CYAN);
    for (uint8_t i = 0; i < n; i++) { t.setCursor(ix, y); t.print(s_rows[i]); y += 16; }
    y += 1;
    font(t, 1);
    t.setTextColor(A);
    char why[48];
    snprintf(why, sizeof why, "WHY: %s", c.why ? c.why : "");
    n = wrap(t, why, iw, 1);
    if (n) { t.setCursor(ix, y); t.print(s_rows[0]); }
    y += 12;

    // From the bottom up: the tiles, then the TIP box sitting on them.
    const int tileY = c.history ? cy + ch - S.tileH : cy + ch - 1;
    font(t, S.bodyFont);
    char tip[96];
    snprintf(tip, sizeof tip, "TIP  %s", c.tip ? c.tip : "");
    const uint8_t tn = wrap(t, tip, iw - 12, 4);
    const int tipH = tn * S.bodyLh + 6;
    const int tipY = tileY - 4 - tipH;
    const int dy = S.bodyFont == 1 ? 1 : 0;
    t.fillRect(ix, tipY, iw, tipH, Theme::blend(Theme::BG, A, 40));
    t.fillRect(ix, tipY, 3, tipH, A);
    for (uint8_t i = 0; i < tn; i++) {
        t.setTextColor(TFT_WHITE);
        t.setCursor(ix + 9, tipY + 3 + i * S.bodyLh + dy);
        t.print(s_rows[i]);
        if (i == 0) {   // the label over its own letters, in the kind's colour
            t.setTextColor(A);
            t.setCursor(ix + 9, tipY + 3 + dy);
            t.print("TIP");
        }
    }

    // The description, a page at a time in the room that is left.
    font(t, S.bodyFont);
    int per = (tipY - 3 - y) / S.bodyLh;
    if (per < 1) per = 1;
    uint8_t dn = wrap(t, c.body, iw, ROWS);
    if (dn > per) {
        // It pages: wrap again with room for the label on each last line.
        font(t, 1);
        const int lw = t.textWidth(" MORE 9/9 >") + 4;
        font(t, S.bodyFont);
        dn = wrap(t, c.body, iw, ROWS, per, iw - lw);
    }
    s_pages = (uint8_t)((dn + per - 1) / per);
    if (!s_pages) s_pages = 1;
    if (s_page >= s_pages) s_page = 0;
    t.setTextColor(TFT_WHITE);
    const int first = s_page * per;
    for (int i = first; i < dn && i < first + per; i++) {
        t.setCursor(ix, y + (i - first) * S.bodyLh);
        t.print(s_rows[i]);
    }
    if (s_pages > 1) {
        font(t, 1);
        char more[16];
        snprintf(more, sizeof more, s_page + 1 < s_pages ? " MORE %u/%u >" : " %u/%u", s_page + 1, s_pages);
        const int mw = t.textWidth(more);
        const int my = y + (per - 1) * S.bodyLh + (S.bodyFont == 1 ? 1 : 4);
        t.fillRect(ix + iw - mw - 2, my - 1, mw + 2, 10, Theme::BG);
        t.setTextColor(A);
        t.setCursor(ix + iw - mw, my);
        t.print(more);
    }

    // The tiles, docked on the frame's bottom edge.
    if (c.history) {
        t.fillRect(cx, tileY, cw, S.tileH, Theme::blend(Theme::BG, A, 25));
        t.drawFastHLine(cx, tileY, cw, A);
        const int cellW = cw / 4;
        const char* vals[3] = { c.seen, c.places, c.first };
        const char* labs[3] = { "SEEN", "PLACES", "FIRST" };
        const Theme::BangersSize ts = Theme::BangersSize::SM;
        for (int k = 0; k < 4; k++) {
            const int tx = cx + k * cellW;
            if (k) t.drawFastVLine(tx, tileY + 4, S.tileH - 8, Theme::blend(Theme::BG, A, 110));
            font(t, 1);
            if (k < 3) {
                Theme::drawBangersSteady(t, tx + 5, tileY + (S.tileH - capH(ts)) / 2, vals[k], TFT_WHITE, ts);
                t.setTextColor(Theme::blend(Theme::BG, TFT_WHITE, 150));
                const int lx = tx + 5 + Theme::bangersTextWidth(vals[k], ts) + 4;
                if (lx + t.textWidth(labs[k]) < tx + cellW - 2) { t.setCursor(lx, tileY + S.tileH / 2 - 2); t.print(labs[k]); }
            } else {
                // The long words where the tile has room, the short ones on the watch.
                const char* st = c.following ? "FOLLOWING" : "STAYS PUT";
                if (5 + t.textWidth(st) > cellW - 2) st = c.following ? "FOLLOWS" : "STAYS";
                t.setTextColor(c.following ? Theme::PINK : Theme::blend(Theme::BG, TFT_WHITE, 150));
                t.setCursor(tx + 5, tileY + S.tileH / 2 - 4);
                t.print(st);
            }
        }
    }
}

void draw(TFT_eSPI& t, int w, int h, uint32_t now) {
    (void)now;
    int bx, by, bw, bh;
    boxFor(w, h, bx, by, bw, bh);
    const Size S = sizeFor(bw, bh);
    const int btnY = by + bh - S.btnH - 4;
    t.fillRoundRect(bx, by, bw, bh, 6, Theme::BG);
    drawBody(t, bx + 3, by + 3, bw - 6, btnY - 3 - (by + 3), S);
    // MuleSkin's window: the old panel's purple frame, drawn last so the
    // banner's square corners sit inside its round ones.
    t.drawRoundRect(bx, by, bw, bh, 6, Theme::PURPLE);
    // The buttons: BACK, MORE only when the text pages, GOT IT.
    static const char* const LABELS[3] = { "[ BACK ]", "[ MORE ]", "[ GOT IT ]" };
    const bool more = s_pages > 1;
    const int nb = more ? 3 : 2, gap = 4, bw1 = (bw - 8 - (nb - 1) * gap) / nb;
    s_back = s_more = s_got = { 0, 0, 0, 0 };
    int x = bx + 4;
    font(t, 1);
    for (int i = 0; i < 3; i++) {
        if (i == 1 && !more) continue;
        Theme::drawButton(t, x, btnY, bw1, S.btnH, LABELS[i], false, 1);
        const Rect r = { (int16_t)x, (int16_t)btnY, (int16_t)bw1, (int16_t)S.btnH };
        if (i == 0) s_back = r; else if (i == 1) s_more = r; else s_got = r;
        x += bw1 + gap;
    }
    font(t, 1);
}

bool buttonCenter(uint8_t i, int& x, int& y) {
    const Rect& r = i == 0 ? s_back : i == 1 ? s_more : s_got;
    if (r.w <= 0) return false;
    x = r.x + r.w / 2; y = r.y + r.h / 2;
    return true;
}

static bool s_byBack = false;
bool closedByBack() { return s_byBack; }

bool tapCloses(int x, int y) {
    static uint32_t last = 0;
    const uint32_t now = millis();
    if (now - last < 250) return false;     // one press, one page
    if (s_more.in(x, y)) { last = now; s_page = (uint8_t)((s_page + 1) % (s_pages ? s_pages : 1)); return false; }
    if (s_back.in(x, y) || s_got.in(x, y)) { last = now; s_page = 0; s_byBack = s_back.in(x, y); return true; }
    return false;
}

}  // namespace InfoCard
