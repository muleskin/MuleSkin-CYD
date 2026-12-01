// MuleSkin-CYD — the MORE INFO card (upstream SquachWatch v1.51.0).
//
// What a detection's MORE INFO page draws: a banner in the device's kind
// colours with its name and a SURE / LIKELY / MAYBE pill, a one-line
// headline, WHY (the reason for the pill), the description -- paged behind
// MORE when it does not fit -- a TIP box exactly as tall as its advice, and
// four tiles along the bottom from the log (SEEN, PLACES, FIRST, and
// FOLLOWING or STAYS PUT). Upstream's card, drawn in MuleSkin's window: a
// purple frame and MuleSkin's own [ BACK ] [ MORE ] [ GOT IT ] buttons. No
// alert skins here, so it is always the card on its own.
//
// How it is reached: whoever has an INFO page up for a device builds the
// card (make(), then fillHistory() when the board has a log row for it) and
// hands it in every frame with feed(); Theme::drawInfoPanel() draws it in
// place of the old panel while it is fresh, and Theme::infoPanelHitDismiss()
// gives it the taps. The RSSI primer and the compact boards (StickS3,
// Cardputer) keep the old panel, as upstream's small boards do.
//
// make() takes the confidence to show when there is no log row -- an alert's
// own, which is what a SCAN result will hand it -- and fillHistory() puts the
// row's in its place when there is one.
#pragma once
#include <stdint.h>
#include <TFT_eSPI.h>
#include "state.h"

namespace InfoCard {

struct Card {
    const char* name;      // the heading (a device page's title, or the type's)
    const char* head;      // one line: what it is
    const char* why;       // why the pill says what it says
    uint8_t     conf;      // 0 MAYBE, 1 LIKELY, 2 SURE
    const char* body;      // the paragraph
    const char* tip;       // what to do
    uint16_t    kindA, kindB;
    bool        history;   // the four tiles: only for a row the board has seen
    char        seen[8];   // "41X"
    char        places[4]; // "3"
    char        first[8];  // "08:12", as the LOG prints it
    bool        following; // FOLLOWING (red) or STAYS PUT
    DetectionType type;
};

// ---- building one (info_card_logic.cpp; no display, host-tested) ----------
// SURE / LIKELY / MAYBE for a confidence: 2, 1, 0.
uint8_t confLevel(Confidence c);
// The different places among a row's stops (Trail): at least 1.
uint8_t distinctPlaces(const Detection& d);
// The card for a device: its page's lines (or its type's), the paragraph
// given, and the pill from `conf` until a log row says otherwise. The
// strings are the tables' own, or the caller's: they must outlive the card.
Card make(DetectionType t, const char* vendor, const char* name, const char* body, Confidence conf);
// The tiles and the pill from this board's own row for the device.
// firstStamp is when the row was first seen, as the LOG prints it.
void fillHistory(Card& c, const Detection& d, const char* firstStamp);

// ---- showing it (info_card.cpp) ----------------------------------------
// The card for this frame. Copied; the strings must outlive it.
void feed(const Card& c, uint32_t now);
// Whether a card was fed this frame or the last (drawInfoPanel asks).
bool fresh(uint32_t now);
void draw(TFT_eSPI& t, int w, int h, uint32_t now);
// A tap while the card is up: true to close it (BACK or GOT IT); MORE turns
// the page and returns false. closedByBack() says which closed it: on an
// alert, BACK goes back to the alert card and GOT IT closes the alert.
bool tapCloses(int x, int y);
bool closedByBack();
// Where the last draw put button i (0 BACK, 1 MORE, 2 GOT IT), for the
// key cursor. False when that button is not up.
bool buttonCenter(uint8_t i, int& x, int& y);

}  // namespace InfoCard
