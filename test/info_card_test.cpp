// MuleSkin-CYD — the MORE INFO card's contents (upstream SquachWatch v1.51.0).
//
// What this guards: the pill reads SURE / LIKELY / MAYBE for HIGH / MED / LOW,
// and a log row's grade wins over the alert's; the tiles count hits, the
// different places among the stops, and FOLLOWING from the trail; every type
// and every device page has its own short lines (a page that fell back to its
// type's would read wrong), MOTOROLA under ALPR and under CAMERA each get
// their own; and nothing is too long for the smallest card.
#include "test_util.h"
#include "info_card.h"
#include "detection_info.h"
#include "device_info.h"
#include "places.h"
#include "trail.h"
#include <cstring>

int main() {
    suite("The pill");
    ck("HIGH is SURE",  InfoCard::confLevel(Confidence::HIGH_CONF) == 2);
    ck("MED is LIKELY", InfoCard::confLevel(Confidence::MED_CONF) == 1);
    ck("LOW is MAYBE",  InfoCard::confLevel(Confidence::LOW_CONF) == 0);

    suite("make(): the type's lines, the page's name, the pill as given");
    {
        InfoCard::Card c = InfoCard::make(DetectionType::AIRTAG, "Apple", "AirTag", "body", Confidence::LOW_CONF);
        ck("name is the type's", strcmp(c.name, "AIRTAG") == 0);
        ck("headline", c.head && strcmp(c.head, "Someone's Find My tracker.") == 0);
        ck("why", c.why && strcmp(c.why, "APPLE FIND MY BROADCAST") == 0);
        ck("tip", c.tip && strstr(c.tip, "Check bags") != nullptr);
        ck("body passed through", strcmp(c.body, "body") == 0);
        ck("MAYBE from the alert", c.conf == 0);
        ck("no tiles without a row", !c.history);
        ck("kind colours set", c.kindA != 0 && c.kindB != 0);
    }
    {
        InfoCard::Card c = InfoCard::make(DetectionType::HACKER, "Flipper", "Flipper Ozzyx", "", Confidence::HIGH_CONF);
        ck("a device page names the card", strcmp(c.name, "FLIPPER ZERO") == 0);
        ck("and gives its own headline", strcmp(c.head, "A Flipper Zero.") == 0);
    }

    suite("fillHistory(): the row's grade and the tiles");
    Places::reset();
    {
        Detection d; memset(&d, 0, sizeof d);
        d.type = DetectionType::AIRTAG; d.conf = Confidence::HIGH_CONF; d.hits = 41;
        uint32_t now = 60000;
        Places::forceNew(now, true);
        Trail::noteSighting(d, -60, now);
        now += 8 * 60000; Places::forceNew(now);
        Trail::noteSighting(d, -62, now);
        now += 9 * 60000; Places::forceNew(now);
        Trail::noteSighting(d, -58, now);
        InfoCard::Card c = InfoCard::make(d.type, nullptr, nullptr, "", Confidence::LOW_CONF);
        InfoCard::fillHistory(c, d, "08:12");
        ck("the row's SURE beats the alert's MAYBE", c.conf == 2);
        ck("tiles on", c.history);
        ck("SEEN 41X", strcmp(c.seen, "41X") == 0);
        ck("PLACES 3", strcmp(c.places, "3") == 0);
        ck("FIRST as given", strcmp(c.first, "08:12") == 0);
        ck("FOLLOWING", c.following);
    }
    {
        Detection d; memset(&d, 0, sizeof d);
        d.conf = Confidence::MED_CONF;   // hits 0, no stops: a fresh row
        InfoCard::Card c{};
        InfoCard::fillHistory(c, d, nullptr);
        ck("a fresh row is seen once", strcmp(c.seen, "1X") == 0);
        ck("and at one place", strcmp(c.places, "1") == 0);
        ck("no stamp reads --:--", strcmp(c.first, "--:--") == 0);
        ck("STAYS PUT", !c.following);
        ck("LIKELY", c.conf == 1);
    }
    {
        Detection d; memset(&d, 0, sizeof d);
        d.stops = 3; d.stopPlace[0] = 4; d.stopPlace[1] = 7; d.stopPlace[2] = 4;
        ck("back where it was: two places, not three", InfoCard::distinctPlaces(d) == 2);
        d.hits = 65535;
        InfoCard::Card c{};
        InfoCard::fillHistory(c, d, "12/31");
        ck("the biggest count fits", strcmp(c.seen, "65535X") == 0);
        ck("a date stamp fits", strcmp(c.first, "12/31") == 0);
    }

    suite("Every page has its own lines");
    for (uint8_t i = 0; i < DeviceInfo::kDeviceCount; i++) {
        const DeviceInfo::Device& p = DeviceInfo::kDevices[i];
        // Reach the page the way a row does: its first vendor label, or its name prefix.
        char vendor[24] = "", name[24] = "";
        if (p.vendors) { strncpy(vendor, p.vendors, sizeof vendor - 1); if (char* bar = strchr(vendor, '|')) *bar = 0; }
        if (p.names)   { strncpy(name, p.names, sizeof name - 1);       if (char* bar = strchr(name, '|')) *bar = 0; }
        if (DeviceInfo::find(p.type, vendor, name) != &p) continue;   // shadowed by an earlier rule
        const DetectionInfo::CardLines page = DetectionInfo::cardLines(p.type, vendor, name);
        const DetectionInfo::CardLines type = DetectionInfo::cardLines(p.type, nullptr, nullptr);
        char what[48];
        // Its own WHY at least: a headline may say what the type's does (HC-05).
        snprintf(what, sizeof what, "%s has its own lines", p.title);
        ck(what, strcmp(page.why, type.why) != 0);
    }
    {
        const DetectionInfo::CardLines alpr = DetectionInfo::cardLines(DetectionType::ALPR, "ALPR-Mtrla", "");
        const DetectionInfo::CardLines cam  = DetectionInfo::cardLines(DetectionType::CAMERA, "MotorolaSol", "");
        ck("MOTOROLA under ALPR is a plate reader", strstr(alpr.head, "plate reader") != nullptr);
        ck("MOTOROLA under CAMERA is not", strstr(cam.head, "plate reader") == nullptr);
    }

    suite("Every type has short lines, none too long for the smallest card");
    for (uint8_t i = 0; i < (uint8_t)DetectionType::COUNT; i++) {
        const DetectionInfo::CardLines L = DetectionInfo::cardLines((DetectionType)i, nullptr, nullptr);
        char what[48];
        snprintf(what, sizeof what, "%s: lines present and short", detectionTypeName((DetectionType)i));
        ck(what, L.head && L.why && L.tip && strlen(L.head) <= 32 && strlen(L.why) <= 30 && strlen(L.tip) <= 62);
    }
    ck("out of range falls back to UNKNOWN's",
       DetectionInfo::cardLines((DetectionType)200, nullptr, nullptr).head ==
       DetectionInfo::cardLines(DetectionType::UNKNOWN, nullptr, nullptr).head);

    return report();
}
