// MuleSkin-CYD -- the Tab5's half turn, as arithmetic (upstream SquachWatch
// v1.51.0's SCREEN CHECK, 0c579d9).
//
// Some Tab5s show the picture upside down where M5Stack's own firmware is
// upright (M5Stack ships three panel/touch pairs in it). The SCREEN CHECK
// (main.cpp, runTab5ScreenCheck) can turn the picture and the touch half a
// turn together. That is a Tab5Panel setting (Tab5Panel::setFlip), apart from
// main.cpp's screenRotation, which stays at 0 on this board
// (SQW_FIXED_LANDSCAPE): the touch fit keeps its rotation-0 shape, and a
// half turn of both the readings and the picture leaves a fit that lined up
// still lined up -- given turnFit() below for a calibrated one
// (test/tab5_flip_test.cpp checks both).
//
// Header-only and free of the board, so the host tests can run it: the blit
// (tab5_blit.cpp), the fallback drawing (tab5_display.cpp) and the touch
// (tab5_panel.cpp) all take their numbers from here.
#pragma once
#include <stdint.h>
#include "touch_fit.h"

namespace Tab5Flip {

// A touch reading in panel pixels (W x H, landscape), half a turn round when
// flip is set, and clamped into int16_t. Not clipped to the panel: a touch
// chip that reports in another frame than M5GFX expects gives numbers
// outside it, and the five-target calibration can still fit them (dropping
// them, as the reading once did, left most of the glass dead on such a unit).
inline void touch(int32_t& x, int32_t& y, bool flip, int32_t W, int32_t H) {
    if (flip) { x = (W - 1) - x; y = (H - 1) - y; }
    if (x < -32000) x = -32000;
    if (x > 32000) x = 32000;
    if (y < -32000) y = -32000;
    if (y > 32000) y = 32000;
}

// A rectangle of the logical picture (W x H), half a turn round.
inline void rect(int32_t& x, int32_t& y, int32_t w, int32_t h, bool flip, int32_t W, int32_t H) {
    if (flip) { x = W - x - w; y = H - y - h; }
}

// The blit (tab5_blit.cpp). The glass is portrait as wired: logical pixel
// (X, Y) of the landscape picture lands at native (nx, ny) = (719 - Y, X)
// before the scale (M5GFX's rotation 1). One logical column is one native
// row, each logical pixel one 32-bit word of two native pixels.
//   - stageWord: which word of the native row logical row ly fills. As
//     built, 359 - ly; half a turn round, ly itself.
//   - nativeRow: the first of the SCALE native rows logical column lx is
//     written to. As built, lx * SCALE; half a turn round, counted from the
//     other end.
inline int32_t stageWord(int32_t ly, bool flip, int32_t words) {
    return flip ? ly : (words - 1) - ly;
}
inline int32_t nativeRow(int32_t lx, bool flip, int32_t logicalW, int32_t scale) {
    return (flip ? (logicalW - 1 - lx) : lx) * scale;
}
// The blit writes columns left to right and syncs each unbroken run of
// native rows at once. As built a run grows down the buffer; half a turn
// round it grows up it. Whether the next column's rows (from ny0) carry on
// the run that starts at runStart and is runRows long:
inline bool runContinues(int32_t runStart, int32_t runRows, int32_t ny0, bool flip, int32_t scale) {
    if (runRows <= 0) return false;
    return flip ? ny0 + scale == runStart : runStart + runRows == ny0;
}

// The touch fit, for the other way up. Tab5Touch turns its readings about
// the panel's middle (touch() above), and the picture turns about the
// screen's; the built-in map (a divide by the scale) gives the same answer
// either way, but a five-target fit of a chip reporting in another frame
// (axes swapped, say: what that calibration is for) would not, and the touch
// would be off after the turn. So the fit is turned with them:
//   F'(r) = screen - F(turn(r)),
// exact for any affine fit. The SCREEN CHECK applies it whenever it turns
// the picture. (Upstream v1.51.0 turns the readings and the picture but not
// the fit.) The board is always at rotation 0 (SQW_FIXED_LANDSCAPE), where
// the fit's native frame is the screen.
inline TouchFit::Fit turnFit(const TouchFit::Fit& f, int32_t W, int32_t H) {
    TouchFit::Fit t = f;
    t.xc = f.w0 - f.xa * (W - 1) - f.xb * (H - 1) - f.xc;
    t.yc = f.h0 - f.ya * (W - 1) - f.yb * (H - 1) - f.yc;
    return t;
}

// The SCREEN CHECK's "did the tap land in the box": with some slack round
// it, since a finger is wider than a pixel.
inline bool inBox(float sx, float sy, int bx, int by, int bw, int bh, int slack) {
    return sx >= bx - slack && sx < bx + bw + slack && sy >= by - slack && sy < by + bh + slack;
}

}  // namespace Tab5Flip
