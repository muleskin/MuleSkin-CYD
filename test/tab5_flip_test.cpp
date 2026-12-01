// Tab5Flip -- include/tab5_flip.h -- the Tab5's SCREEN CHECK half turn.
//
// The picture, the touch and the touch fit all turn together, and the blit
// writes the turned picture into a portrait framebuffer column by column.
// Each is a sign slip away from a picture that is right but a touch that
// lands half a screen off, or a blit that leaves one line stale: checked here
// against the 720x1280 framebuffer as plain numbers.
#include "tab5_flip.h"
#include "test_util.h"
#include <cstring>
#include <vector>

using namespace Tab5Flip;

static const int PANEL_W = 1280, PANEL_H = 720;   // the touch's frame (landscape panel pixels)
static const int NAT_W = 720, NAT_H = 1280;       // the framebuffer, portrait as wired
static const int LW = 640, LH = 360, SCALE = 2;   // the logical picture
static const int WORDS = NAT_W / SCALE;           // one logical pixel per 32-bit word

// Where logical (X, Y) lands in the framebuffer: the first native x (of the
// word's two pixels) and the first native row (of SCALE).
static void nativeOf(int X, int Y, bool flip, int& nx, int& ny) {
    nx = stageWord(Y, flip, WORDS) * SCALE;
    ny = nativeRow(X, flip, LW, SCALE);
}

int main() {
    suite("Touch readings, half a turn round");
    {
        int32_t x = 100, y = 50;
        touch(x, y, false, PANEL_W, PANEL_H);
        ck("not flipped: as read", x == 100 && y == 50);
        touch(x, y, true, PANEL_W, PANEL_H);
        ck("flipped: (1279 - x, 719 - y)", x == 1179 && y == 669);
        touch(x, y, true, PANEL_W, PANEL_H);
        ck("twice is as read", x == 100 && y == 50);
        x = 0; y = 0; touch(x, y, true, PANEL_W, PANEL_H);
        ck("a corner goes to the far corner", x == PANEL_W - 1 && y == PANEL_H - 1);
        x = -40; y = 1500; touch(x, y, false, PANEL_W, PANEL_H);
        ck("off the panel is kept, not dropped", x == -40 && y == 1500);
        x = 70000; y = -70000; touch(x, y, false, PANEL_W, PANEL_H);
        ck("clamped into int16_t", x == 32000 && y == -32000);
    }

    suite("The fallback drawing's rectangles");
    {
        int32_t x = 10, y = 20; rect(x, y, 30, 40, false, LW, LH);
        ck("not flipped: as given", x == 10 && y == 20);
        rect(x, y, 30, 40, true, LW, LH);
        ck("flipped: from the far corner", x == LW - 40 && y == LH - 60);
        rect(x, y, 30, 40, true, LW, LH);
        ck("twice is as given", x == 10 && y == 20);
        x = 0; y = 0; rect(x, y, LW, LH, true, LW, LH);
        ck("the whole screen is still the whole screen", x == 0 && y == 0);
        x = 5; y = 7; rect(x, y, 1, 1, true, LW, LH);
        ck("one pixel: (639 - x, 359 - y)", x == LW - 1 - 5 && y == LH - 1 - 7);
    }

    suite("The blit's mapping into the portrait framebuffer");
    {
        int nx, ny;
        nativeOf(0, 0, false, nx, ny);
        ck("as built: top left at native (718, 0)", nx == NAT_W - SCALE && ny == 0);
        nativeOf(LW - 1, LH - 1, false, nx, ny);
        ck("as built: bottom right at native (0, 1278)", nx == 0 && ny == NAT_H - SCALE);
        // Every logical pixel, both ways: the flipped place is the as-built
        // place half a turn round in the framebuffer, and no two logical
        // pixels share a word.
        bool halfTurn = true, flipSame = true;
        for (int X = 0; X < LW; X++)
            for (int Y = 0; Y < LH; Y++) {
                int ax, ay, fx, fy;
                nativeOf(X, Y, false, ax, ay);
                nativeOf(X, Y, true, fx, fy);
                // A SCALE x SCALE block at (ax, ay) turned is the block at
                // (NAT_W - SCALE - ax, NAT_H - SCALE - ay).
                if (fx != NAT_W - SCALE - ax || fy != NAT_H - SCALE - ay) halfTurn = false;
                // ...and the pixel half a turn round on the screen, flipped,
                // lands where this one did as built.
                int px, py;
                nativeOf(LW - 1 - X, LH - 1 - Y, true, px, py);
                if (px != ax || py != ay) flipSame = false;
            }
        ck("flipped = the framebuffer turned half round", halfTurn);
        ck("flipped (639-X, 359-Y) lands where (X, Y) did", flipSame);
        std::vector<uint8_t> hit((size_t)NAT_W / SCALE * (NAT_H / SCALE), 0);
        bool cover = true;
        for (int X = 0; X < LW; X++)
            for (int Y = 0; Y < LH; Y++) {
                int fx, fy;
                nativeOf(X, Y, true, fx, fy);
                if (fx < 0 || fy < 0 || fx >= NAT_W || fy >= NAT_H) { cover = false; continue; }
                uint8_t& h = hit[(size_t)(fy / SCALE) * (NAT_W / SCALE) + fx / SCALE];
                if (h) cover = false;
                h = 1;
            }
        for (uint8_t h : hit) if (!h) cover = false;
        ck("flipped: every framebuffer word written once", cover);
    }

    suite("The blit's runs of synced rows");
    for (int f = 0; f < 2; f++) {
        const bool flip = f == 1;
        // Columns 10-19 and 30-39 changed: two runs, each exactly its rows.
        struct Run { int start, rows; };
        std::vector<Run> runs;
        int runStart = -1, runRows = 0;
        auto flush = [&]() { if (runRows > 0) runs.push_back({runStart, runRows}); runStart = -1; runRows = 0; };
        for (int lx = 0; lx < LW; lx++) {
            const bool changed = (lx >= 10 && lx < 20) || (lx >= 30 && lx < 40);
            if (!changed) { flush(); continue; }
            const int ny0 = nativeRow(lx, flip, LW, SCALE);
            if (runRows && !runContinues(runStart, runRows, ny0, flip, SCALE)) flush();
            if (runRows == 0 || flip) runStart = ny0;
            runRows += SCALE;
        }
        flush();
        const int a0 = flip ? nativeRow(19, true, LW, SCALE) : 20, b0 = flip ? nativeRow(39, true, LW, SCALE) : 60;
        ck(flip ? "flipped: two runs" : "as built: two runs", runs.size() == 2);
        ck(flip ? "flipped: the first is columns 10-19's rows" : "as built: the first is columns 10-19's rows",
           runs.size() == 2 && runs[0].start == a0 && runs[0].rows == 20);
        ck(flip ? "flipped: the second is columns 30-39's rows" : "as built: the second is columns 30-39's rows",
           runs.size() == 2 && runs[1].start == b0 && runs[1].rows == 20);
        // The whole frame changed: one run over every row.
        runs.clear(); runStart = -1; runRows = 0;
        for (int lx = 0; lx < LW; lx++) {
            const int ny0 = nativeRow(lx, flip, LW, SCALE);
            if (runRows && !runContinues(runStart, runRows, ny0, flip, SCALE)) flush();
            if (runRows == 0 || flip) runStart = ny0;
            runRows += SCALE;
        }
        flush();
        ck(flip ? "flipped: a whole frame is one run of 1280" : "as built: a whole frame is one run of 1280",
           runs.size() == 1 && runs[0].start == 0 && runs[0].rows == NAT_H);
    }

    suite("The touch lines up after the turn");
    {
        // The built-in map: panel pixels divided by the scale (main.cpp's
        // initTouchFit from TAB5_CAP_*), rotation 0.
        const TouchFit::Fit builtIn = TouchFit::fromRanges(0, PANEL_W, 0, PANEL_H, LW, LH);
        // A finger on the glass over logical pixel (100, 50) as built; the
        // touch reads panel (201, 101).
        float sx, sy;
        int32_t a = 201, b = 101;
        TouchFit::toScreen(builtIn, (float)a, (float)b, 0, sx, sy);
        ck("as built: the tap is on (100, 50)", (int)sx == 100 && (int)sy == 50);
        // Turned: the same finger reads half a turn round, and the picture
        // under it is now logical (539, 309).
        touch(a, b, true, PANEL_W, PANEL_H);
        TouchFit::toScreen(builtIn, (float)a, (float)b, 0, sx, sy);
        ck("flipped, built-in map unturned: on (539, 309)", (int)sx == LW - 1 - 100 && (int)sy == LH - 1 - 50);
        const TouchFit::Fit turnedB = turnFit(builtIn, PANEL_W, PANEL_H);
        TouchFit::toScreen(turnedB, (float)a, (float)b, 0, sx, sy);
        ckf("flipped, built-in map turned: x within a pixel", sx, LW - 1 - 100 + 0.5f, 1.0f);
        ckf("flipped, built-in map turned: y within a pixel", sy, LH - 1 - 50 + 0.5f, 1.0f);

        // A chip that reports in its own portrait frame (what the five-target
        // calibration is for): raw a = panel y, raw b = 1279 - panel x. The
        // fit the calibration would find maps it back exactly.
        TouchFit::Fit cal;
        cal.xa = 0; cal.xb = -0.5f; cal.xc = 1279 * 0.5f;
        cal.ya = 0.5f; cal.yb = 0;  cal.yc = 0;
        cal.w0 = LW; cal.h0 = LH;
        const int px = 201, py = 101;   // the finger, in panel pixels
        int32_t ra = py, rb = 1279 - px;
        TouchFit::toScreen(cal, (float)ra, (float)rb, 0, sx, sy);
        ck("calibrated chip, as built: the tap is on (100, 50)", (int)sx == 100 && (int)sy == 50);
        touch(ra, rb, true, PANEL_W, PANEL_H);   // Tab5Touch turns the reading
        TouchFit::toScreen(cal, (float)ra, (float)rb, 0, sx, sy);
        ck("calibrated chip, flipped, fit unturned: OFF (upstream)", !((int)sx == LW - 1 - 100 && (int)sy == LH - 1 - 50));
        const TouchFit::Fit turnedC = turnFit(cal, PANEL_W, PANEL_H);
        TouchFit::toScreen(turnedC, (float)ra, (float)rb, 0, sx, sy);
        ckf("calibrated chip, flipped, fit turned: x", sx, LW - 1 - 100 + 0.5f, 1.0f);
        ckf("calibrated chip, flipped, fit turned: y", sy, LH - 1 - 50 + 0.5f, 1.0f);
        // Turned twice is the fit it was.
        const TouchFit::Fit back = turnFit(turnedC, PANEL_W, PANEL_H);
        ck("turned twice is the fit it was",
           fabsf(back.xc - cal.xc) < 1e-3f && fabsf(back.yc - cal.yc) < 1e-3f && back.xa == cal.xa && back.yb == cal.yb);
    }

    suite("The SCREEN CHECK's box");
    {
        ck("inside", inBox(150, 150, 70, 110, 190, 120, 30));
        ck("in the slack", inBox(45, 100, 70, 110, 190, 120, 30));
        ck("past the slack", !inBox(39, 150, 70, 110, 190, 120, 30));
        ck("far off", !inBox(500, 300, 70, 110, 190, 120, 30));
    }
    return report();
}
