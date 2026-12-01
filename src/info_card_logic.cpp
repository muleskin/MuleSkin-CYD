// MuleSkin-CYD — the MORE INFO card's contents: its short lines per type and
// device page (tools/card_text.json, generated into card_text.inc), and the
// pill and tiles from a log row. No display here, so the host tests link it.
// See include/info_card.h.
#include "info_card.h"
#include "detection_info.h"
#include "device_info.h"
#include "trail.h"
#include <stdio.h>
#include <string.h>

namespace DetectionInfo {

struct CardType { const char* head; const char* why; const char* tip; uint16_t a, b; };
struct CardPage { DetectionType type; const char* title; const char* head; const char* why; const char* tip; };
#include "card_text.inc"
static_assert(sizeof(CARD_TYPES) / sizeof(CARD_TYPES[0]) == (size_t)DetectionType::COUNT,
              "every DetectionType needs a line in tools/card_text.json, in enum order");

CardLines cardLines(DetectionType t, const char* vendor, const char* name) {
    uint8_t idx = (uint8_t)t;
    if (idx >= (uint8_t)DetectionType::COUNT) idx = 0;
    const CardType& ct = CARD_TYPES[idx];
    CardLines c = { ct.head, ct.why, ct.tip, ct.a, ct.b };
    if (const DeviceInfo::Device* d = DeviceInfo::find(t, vendor, name)) {
        for (const CardPage& p : CARD_PAGES)
            if (p.type == d->type && strcmp(p.title, d->title) == 0) { c.head = p.head; c.why = p.why; c.tip = p.tip; break; }
    }
    return c;
}

}  // namespace DetectionInfo

namespace InfoCard {

uint8_t confLevel(Confidence c) {
    return c == Confidence::HIGH_CONF ? 2 : c == Confidence::MED_CONF ? 1 : 0;
}

uint8_t distinctPlaces(const Detection& d) {
    uint8_t places = 0;
    const uint8_t stops = d.stops < Detection::STOPS_N ? d.stops : Detection::STOPS_N;
    for (uint8_t a = 0; a < stops; a++) {
        bool dup = false;
        for (uint8_t b = 0; b < a; b++) if (d.stopPlace[b] == d.stopPlace[a]) dup = true;
        if (!dup) places++;
    }
    return places ? places : 1;
}

Card make(DetectionType t, const char* vendor, const char* name, const char* body, Confidence conf) {
    Card c{};
    const DetectionInfo::CardLines L = DetectionInfo::cardLines(t, vendor, name);
    const DeviceInfo::Device* page = DeviceInfo::find(t, vendor, name);
    c.name  = page ? page->title : detectionTypeName(t);   // titleFor()'s answer
    c.head  = L.head; c.why = L.why; c.tip = L.tip;
    c.kindA = L.kindA; c.kindB = L.kindB;
    c.body  = body;
    c.type  = t;
    c.conf  = confLevel(conf);
    return c;
}

void fillHistory(Card& c, const Detection& d, const char* firstStamp) {
    c.conf    = confLevel(d.conf);
    c.history = true;
    snprintf(c.seen, sizeof c.seen, "%uX", (unsigned)(d.hits ? d.hits : 1));
    snprintf(c.places, sizeof c.places, "%u", (unsigned)distinctPlaces(d));
    snprintf(c.first, sizeof c.first, "%s", firstStamp ? firstStamp : "--:--");
    c.following = Trail::following(d);
}

}  // namespace InfoCard
