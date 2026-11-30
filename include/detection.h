// MuleSkin-CYD — DetectionEngine public API
#pragma once
#include "state.h"
#include "sd_log.h"
#include "remote_id.h"
#include "spam_watch.h"
#include "home_aps.h"
#include <Preferences.h>
#include <cstring>   // memcmp, for the inline isWatched()/isHunted() below


// The BLE scan is restarted once a minute, which is what frees NimBLE's record
// of every device that never answered a scan request -- see scanFlushTick() in
// detection.cpp for the leak that closes. These say what each restart gave
// back, so the diagnostics screen can show whether it is doing anything.
struct ScanFlushStats {
    uint32_t count;        // restarts since boot
    uint32_t lastFreed;    // heap bytes the last one gave back
    uint32_t totalFreed;   // ...and all of them together
};
ScanFlushStats scanFlushStats();

// The heap at each step of the radios coming up, for DIAGNOSTICS: a board
// that is short of heap in one place and not another says WHICH radio took
// it only if someone wrote the numbers down on the way. free/largest, bytes.
struct BootHeap {
    uint32_t wifiFree, wifiLargest;   // WiFi sniffing on, Bluetooth not yet
    uint32_t bleFree,  bleLargest;    // the Bluetooth scan just started
};
BootHeap bootHeap();
bool     scanPassiveNow();   // the scan is passive right now (the room, or heap pressure)
// One LIVE VIEW line for `d` (see detection.cpp); g_liveOn says whether to.
void printLive(const Detection& d, bool again);
extern volatile bool g_liveOn;
uint32_t advertRate();       // adverts/s the radio handed over in the last second
uint32_t wifiFramesSeen();   // frames the WiFi sniffer has been handed since boot
#if defined(TWATCH_S3)
// Bluetooth addresses heard that were not heard in the last five to ten
// minutes: something just arrived. The watch opens its WiFi window early on
// one. bleArrivalsRoll() is called from loop() and ages the memory.
uint32_t bleArrivals();
void     bleArrivalsRoll(uint32_t now);
#endif
void     radioReport(bool withScan);   // the RADIO console command
#if SQW_WIFI_5G
bool     wifi5Enabled();                // 5 GHz on, and the radio accepted some channels
void     setWifi5Enabled(bool on);      // takes effect at the next sweep
#endif
extern char g_bootRadioLine[192];
// HUMAN SENSING on the boards with the extra screens (SENSE_RICH) listens to
// the whole channel while it has the radio, for SCOPE's paths. The detector's
// promiscuous handler stays installed, so it is told to drop what it is fed
// until sensing hands the radio back. (Upstream SquachWatch v1.49.)
extern volatile bool g_sniffMuted;     // how the radios started this boot
uint32_t advertsSeen();      // adverts the radio has handed over since boot, seatbelt or not
const volatile uint32_t* advertKinds();   // [ind, direct, scan, nonconn, other] since boot
// The scan window, 1..100 of the 100 ms interval, changed live: WINDOW N on
// the console. For pricing the WiFi/Bluetooth radio-time trade on the bench.
void     setScanWindow(uint8_t w);
// The window the scan runs at when nothing special is going on: the watch's
// battery setting, or 75 on the cable.
void     setScanWindowBase(uint8_t w);
void     setScanInterval(uint16_t ms, uint8_t window);   // bench: INTERVAL ms window
// SCAN ACTIVE / SCAN PASSIVE / SCAN AUTO on the console: pin the scan mode
// for a bench flood, or hand it back to the room. 0 auto, 1 active, 2 passive.
void     setScanPin(uint8_t pin);
uint32_t advertsDropped();   // adverts the seatbelt refused for want of heap
// LOG on the console: the RAM log as the LOG screen reads it, newest first,
// with KEPT on the rows the black box brought back from an earlier boot.
void     logDump();

class DetectionEngine {
public:
    bool     init();
    void     loop();
    void     clearLog();
    uint8_t  logCount() const { return _logCount; }
    // How many rows the log has ever taken (never reset by eviction): how
    // fast the devices around are changing. See tracker_follow.h.
    uint32_t newRows() const { return _newRows; }
    bool     sdReady() const;   // the SD card log is writing (SELFTEST)
    const Detection* logAt(uint8_t idx) const;     // 0 = newest
    const Detection* latest() const { return _latest; }
    // Whether latest() is a row the log had never held, as opposed to a
    // device that went stale and came back -- which the engine announces
    // again (firstSeen is reset in the reactivation branches, so the alert
    // card goes up for it too). A re-sighting is news to the screen, not to
    // the room; the CrowPanel 7's buzzer reads this to tell the two apart.
    // Nothing else can: hits climbs per frame on WiFi, and alerts only
    // moves under AUTO SNOOZE. True to the RAM log only -- a device evicted
    // from the ring and seen again reads as new, as the LOG screen shows it.
    bool latestIsNew() const { return _latestNew; }
    // Bumped every time latest() is pointed at a sighting worth announcing (a
    // new row, a device coming back, a deauth flood). The screens remember
    // the last number they announced, so a catch is announced once, whenever
    // the loop gets to it -- not only if it got there within 200 ms.
    uint32_t latestSeq() const { return _latestSeq; }
    uint16_t countByType(DetectionType t) const { return _typeCounts[(uint8_t)t]; }

    // Lifetime total across reboots (persisted to NVS), unlike the
    // live _typeCounts above which decay when a detection goes stale.
    uint32_t lifetimeTotal() const { return _lifetimeTotal; }

    // Lifetime count PER TYPE, surviving reboots -- the live _typeCounts
    // decay as detections go stale, so they cannot answer "how many Flock
    // cameras have I ever logged". This is the number a long-haul reward
    // would be built on. Returns 0 for an out-of-range type.
    uint32_t lifetimeTypeCount(DetectionType t) const {
        return ((uint8_t)t < (uint8_t)DetectionType::COUNT)
               ? _lifetimeByType[(uint8_t)t] : 0u;
    }

    // Settings-menu "reset stats" action: zeroes the persisted lifetime
    // total and the live per-type counters. Does not touch the log
    // itself — that's clearLog()'s job.
    void resetLifetime();

    // Called from the promiscuous WiFi Rx callback (IRAM_ATTR context).
    // Posts a 6-byte MAC + RSSI for later processing in loop(). ssid is
    // optional (nullptr/empty for probe requests and data frames, which
    // don't carry one) — beacon frames pass the AP's SSID so it can be
    // matched against the SSID-prefix table as a fallback when the OUI
    // itself doesn't match anything (e.g. an Axon/Flock unit in pairing
    // mode, running on a WiFi module OUI we don't otherwise recognize).
    // `pwnagotchi` says the SSID field is carrying a pwnagotchi's own name
    // rather than a network name -- see pwnagotchiName(). It travels as a
    // flag instead of being re-derived in processWiFiQ() because the JSON
    // it came from is in the frame, and the frame is gone by then.
    void IRAM_ATTR postWiFi(const uint8_t* mac, int8_t rssi, uint8_t channel,
                            const char* ssid = nullptr, bool encrypted = false,
                            bool pwnagotchi = false, bool drone = false, bool probeResp = false);

    // Called from the promiscuous WiFi Rx callback (IRAM_ATTR context)
    // when a deauthentication management frame is seen. A single
    // frame is completely normal WiFi traffic (a phone disconnecting,
    // an AP restarting) -- it's a BURST that indicates an actual
    // attack, which processDeauthQ() (run from loop()) is what
    // actually decides, via a rolling window + cooldown rather than
    // firing per frame.
    void IRAM_ATTR postDeauth(const uint8_t* mac, int8_t rssi, uint8_t channel, bool bcast = false);

    // Called from the BLE scan callback when a hit is found.
    void postBle(Detection d);

    // ---- Remote ID ---------------------------------------------------
    // Feeds one raw advertisement through the ASTM F3411 decoder. Safe to
    // call for every advert; it returns immediately for anything that is
    // not a Remote ID message.
    //
    // Only ONE aircraft is kept, the most recent, and it resets whenever a
    // different MAC starts talking. A drone sends Basic ID, Location and
    // System as separate adverts, so a single accumulating record is what
    // turns three partial messages into one useful answer -- and one
    // record is the right number for a screen this size, where the
    // question is "what is that thing" rather than "catalogue the sky".
    void mergeRemoteId(const uint8_t* mac, const uint8_t* payload, uint8_t len);
    const RemoteId::Info& remoteId() const { return _rid; }
    const uint8_t*        remoteIdMac() const { return _ridMac; }

    // Called from the BT Classic inquiry callback when a name match hits.
    void postBtClassic(Detection d);

    // A catch with a made-up address, from loop(): a LoRaWAN operator's
    // network (Lora::OpAlert, goneMs LORA_GONE_MS) or HUMAN SENSING's motion
    // (MOTION_GONE_MS). The same merge by address as postBle(), with one
    // difference that is the reason it is separate: postBle() re-announces a
    // row that went stale, and a row goes stale after STALE_MS of silence.
    // That is right for an AirTag, which advertises every two seconds, and
    // wrong for a network whose meters speak every ten minutes, or a room
    // where somebody stops and starts -- every report would be a comeback and
    // every comeback an alert. Here a row comes back quietly unless it has
    // been unheard for goneMs.
    void postKeyed(Detection d, uint32_t goneMs);
    static const uint32_t LORA_GONE_MS = 60UL * 60UL * 1000UL;   // long enough to mean you left
    // ...and how long before its row stops counting as here (expireStale).
    static const uint32_t LORA_STALE_MS = 10UL * 60UL * 1000UL;
    // A still room for this long, and the next movement is news again.
    static const uint32_t MOTION_GONE_MS = 5UL * 60UL * 1000UL;

    // ---- Raw WiFi network scan (WIFI NETWORKS' add screen) -----------
    // Pauses the continuous signature-matched scan and runs a real
    // one-shot WiFi.scanNetworks() AP sweep instead of the continuous
    // promiscuous-frame sniffer -- only one of the two is ever active at
    // a time, which keeps this from needing its own memory budget.
    // stopRawScan() ends it and resumes the continuous scan; safe to call
    // even when it is not running.
    void     startRawWifiScan();
    bool     rawWifiScanDone() const;
    uint8_t  rawWifiCount() const;
    const char* rawWifiSsid(uint8_t idx) const;        // "" if idx is out of range
    int8_t   rawWifiRssi(uint8_t idx) const;
    uint8_t  rawWifiChannel(uint8_t idx) const;
    bool     rawWifiOpen(uint8_t idx) const;            // true = no encryption
    const uint8_t* rawWifiBssid(uint8_t idx) const;     // nullptr if idx is out of range -- for watchWifi()

    void     stopRawScan();

    // Bluetooth update mode (see ota_ble.h) gets the radio to itself: BLE
    // scanning, WiFi capture and mesh advertising all stop until
    // stopUpdateRadio(). Call startUpdateRadio() BEFORE OtaBle::begin().
    // A boot without the Bluetooth stack (call before init()): HUMAN SENSING
    // on a board with no PSRAM needs its heap. bleUp() says whether this boot
    // has the stack.
    static void skipBleThisBoot();
    static bool bleUp();
    void     startUpdateRadio();
    void     stopUpdateRadio();
    // The watch's duty cycle: WiFi off (and BLE scanning too, if asked)
    // until wakeRadios(). False when something else owns the radio.
    bool     restRadios(bool bleToo);
    void     wakeRadios();
    bool     radiosResting() const;
    // True while startUpdateRadio() has the radio (a WiFi join for an update
    // or the clock): nothing is being scanned until stopUpdateRadio().
    bool     updateRadioOn() const;
    // Nothing else owns the radio: no update or time join, no raw WiFi scan,
    // no rest. What a PUSH join waits for before it borrows it.
    bool     radioFree() const;
    // PUSH AT HOME: the home network's name (the saved one marked USE), and
    // whether a beacon of it was heard in the last HOME_MS. A beacon can be
    // faked, so this only ever makes pushes QUIETER, never louder.
    static const uint32_t HOME_MS = 5u * 60u * 1000u;
    void     setHomeSsid(const char* ssid);
    bool     homeInView(uint32_t now) const { return _homeSeenMs && now - _homeSeenMs < HOME_MS; }
    const char* homeSsid() const   { return _homeSsid; }
    // The home network's own access points (home_aps.h): once one is
    // learned, a beacon of the home name from anywhere else is not home.
    HomeAps::Set&       homeAps()       { return _homeAps; }
    const HomeAps::Set& homeAps() const { return _homeAps; }
    uint32_t    homeSeenMs() const { return _homeSeenMs; }   // 0: not heard since it was set

    // ---- Watched target ("stalker tracker") --------------------------
    // Session-only (not persisted to NVS -- resets on reboot). One
    // target at a time; setting a new one replaces whatever was being
    // watched before. Set from the LOG screen (long-press a row). Checked against every BLE advertisement / WiFi frame
    // already being parsed for the continuous scan, regardless of
    // whether it matches a known vendor signature -- watching fires
    // even for a completely generic/unknown device, since that's the
    // whole point. Note: BLE addresses on many modern devices (AirTags,
    // iPhones) rotate periodically specifically to defeat this kind of
    // tracking-by-MAC, so this isn't foolproof for a determined target
    // -- it still catches most consumer gear, which doesn't rotate.
    enum class WatchKind : uint8_t { NONE, BLE, WIFI };
    void watchBle(const uint8_t* mac, const char* name);
    void watchWifi(const uint8_t* bssid, const char* ssid);
    void clearWatch();
    WatchKind watchKind() const { return _watchKind; }
    const char* watchLabel() const { return _watchLabel; }
    // True when this exact address is the one currently being watched -- what
    // makes the confirm panel's WATCH button a toggle rather than a one-way
    // door, the same way IGNORE already reads IgnoreList::contains(). The kind
    // has to match too: a BLE address and a WiFi BSSID are separate
    // namespaces, so a collision across them would be a wrong answer rather
    // than a near miss.
    // ---- AUTO SNOOZE -----------------------------------------------------
    // How much stronger a device has to come back before it may interrupt
    // again once it has used up its allowance. RSSI wobbles by about five
    // dB sample to sample with nothing moving, so a bare "stronger than last
    // time" is beaten by noise on the first reading and the setting does
    // nothing at all.
    static const int8_t   QUIET_MARGIN_DB = 7;
    // ...and how long a device has to be gone before its allowance is handed
    // back. Without this the bar only ever rises, so the device that once
    // came closest becomes the one you can never hear from again -- which is
    // backwards on a detector.
    static const uint32_t QUIET_DECAY_MS  = 30u * 60u * 1000u;

    // Whether this sighting is allowed to raise the full ALERT screen, and
    // the bookkeeping that goes with it -- call it once, at the moment an
    // alert would be raised, and obey the answer.
    //
    // `afterN` is Settings::autoQuietAfter(); 0 means the feature is off and
    // everything is allowed through. `exempt` is for the devices that must
    // always get through whatever they have cost you -- the one you asked to
    // WATCH, above all.
    //
    // `still` is the watch sitting still (see twatchStill()). A device's
    // allowance normally comes back half an hour after its last alert, which
    // for a Ring camera bobbing in and out all night is five more alerts every
    // half hour. On a still watch it comes back only when the device was
    // really gone for half an hour. Boards with no motion sensor pass false.
    enum class AlertGate : uint8_t {
        ALLOW,        // let it interrupt
        ALLOW_LAST,   // let it interrupt, and this was its last free one
        HOLD,         // it has not come closer; do not interrupt
    };
    // Inline because the emulator swaps src/detection.cpp for a stand-in
    // (sim/detection_sim.cpp) and this is pure arithmetic over the log --
    // one copy here means the emulator gates alerts exactly as the board
    // does, instead of a second implementation drifting from this one.
    // The spam-flood watch: see spam_watch.h. The alert gate in main.cpp asks
    // it; the engine feeds it from expireStale() and a once-a-minute count.
    SpamWatch& spam() { return _spam; }

    AlertGate alertGate(const uint8_t* mac, uint8_t afterN, bool exempt, bool still = false) {
    if (afterN == 0 || exempt) return AlertGate::ALLOW;
    const uint32_t now = millis();
    for (uint8_t i = 0; i < _logCount; i++) {
        const uint8_t slot = (_logHead + LOG_CAP - 1 - i) % LOG_CAP;
        if (memcmp(_log[slot].mac, mac, 6) != 0) continue;
        Detection& d = _log[slot];
        // HUMAN SENSING's movement has no signal of its own to come closer
        // with -- the RSSI is the router's, which does not move -- so the
        // bar below would hold it for half an hour after a few alerts. Its
        // pace is postKeyed()'s instead: news only after MOTION_GONE_MS still.
        if (d.type == DetectionType::MOTION) return AlertGate::ALLOW;

        const uint16_t nowMin = (uint16_t)(now / 60000u);
        const bool     gone   = (uint16_t)(nowMin - d.askedMin) > QUIET_DECAY_MS / 60000u;
        d.askedMin = nowMin;

        // Gone long enough to have earned a clean slate.
        if (d.alerts && (gone || (!still && (now - d.lastAlertMs) > QUIET_DECAY_MS))) {
            d.alerts   = 0;
            d.quietBar = 0;
        }

        if (d.alerts < afterN) {
            d.alerts++;
            d.lastAlertMs = now;
            // The bar is the strongest it has ever interrupted at, not the
            // last one: five alerts at -80 and one at -60 should leave a
            // device having to beat -60.
            if (d.alerts == 1 || d.rssi > d.quietBar) d.quietBar = d.rssi;
            return (d.alerts == afterN) ? AlertGate::ALLOW_LAST : AlertGate::ALLOW;
        }

        // Out of free ones. It has to come closer than it ever has, by
        // enough that noise cannot do it for it.
        if (d.rssi >= (int)d.quietBar + QUIET_MARGIN_DB) {
            d.quietBar    = d.rssi;      // the new bar to beat
            d.lastAlertMs = now;
            return AlertGate::ALLOW;
        }
        return AlertGate::HOLD;
    }
    return AlertGate::ALLOW;             // not in the log: nothing to go on
    }

    bool isWatched(const uint8_t* mac, bool ble) const {
        if (_watchKind != (ble ? WatchKind::BLE : WatchKind::WIFI)) return false;
        return memcmp(mac, _watchMac, 6) == 0;
    }

    // Recent signal-strength history for the current watch target --
    // sampled independently of the alert cooldown above (every ~2s the
    // target is actually seen, not just once per 30s alert), so it
    // fills in fast enough to show a real trend the first time someone
    // looks at the watch-alert screen. Reset whenever the watched
    // target changes. idx 0 = oldest, ascending -- a sparkline reads
    // left-to-right as time moving forward, the opposite convention
    // from logAt()'s newest-first list.
    uint8_t watchRssiCount() const { return _watchRssiCount; }
    int8_t  watchRssiAt(uint8_t idx) const;

    // True exactly once per hit (consumed on read) -- main.cpp polls
    // this once per CLEAR-loop tick to trigger the dedicated
    // watch-alert screen. Cooldown-gated (see WATCH_COOLDOWN_MS) so a
    // target that just sits nearby doesn't re-fire every single
    // advertisement/frame.
    bool watchHitPending();
    // A hit on the current watch as though it had just been heard at this
    // signal, cooldown and all -- for the console's WATCHTEST, which picks
    // a device out of the log rather than waiting for one to be heard.
    void forceWatchHit(int8_t rssi) {
        recordWatchRssi(rssi);
        _watchLastHitMs = millis();
        _watchHitFlag   = true;
    }

    // ---- Hunt target (HUNT MODE's live gauge) -------------------------
    // A second, completely independent slot from the watch target above
    // -- picking HUNT on a device no longer overwrites whatever's being
    // passively WATCHed (or vice versa), so you can leave a watch
    // running in the background and go fox-hunt something else entirely
    // without losing it. Same session-only lifetime, same one-target-
    // at-a-time replacement rule, just its own mac/label/RSSI history.
    // No alert flag/cooldown of its own -- HUNT MODE is a screen you're
    // actively looking at already, so there's nothing to pop up over.
    void huntBle(const uint8_t* mac, const char* name);
    void huntWifi(const uint8_t* bssid, const char* ssid);
    void clearHunt();
    // The hunted tag changed its address (TrackerFollow linked the two in
    // main.cpp): the hunt carries on at the new one, keeping its label and
    // its readings. MuleSkin's form of upstream's phone-ID hunt follow,
    // which hangs off the SCAN screen MuleSkin does not have.
    void retargetHunt(const uint8_t* mac);
    // The hunt half of isWatched(), and for the same reason: HUNT was the
    // other one-way door -- clearHunt() had no caller outside the wipe, so a
    // hunt could only be replaced, never ended.
    bool isHunted(const uint8_t* mac, bool ble) const {
        if (_huntKind != (ble ? WatchKind::BLE : WatchKind::WIFI)) return false;
        return memcmp(mac, _huntMac, 6) == 0;
    }
    WatchKind huntKind() const { return _huntKind; }
    const char* huntLabel() const { return _huntLabel; }
    uint8_t huntRssiCount() const { return _huntRssiCount; }
    int8_t  huntRssiAt(uint8_t idx) const;

    // Called from the BLE scan callback (every advertisement, any
    // mode) -- public for the same reason postBle() is:
    // the callback lives in a separate class, not a DetectionEngine
    // member.
    void checkWatchBle(const uint8_t* mac, int8_t rssi);
    void checkHuntBle(const uint8_t* mac, int8_t rssi);

    // SD log helper accessor.
    SdLog& sd() { return _sd; }

    // Rough per-channel activity level for the spectrum-waterfall
    // background (0..100, quiet..very active) — not a real dBm
    // reading, just how strong/recent the loudest frame seen on that
    // channel during the last hop cycle was, decaying over time.
    // channel is 1..13; anything else returns 0.
    uint8_t channelActivity(uint8_t channel) const {
        return (channel >= 1 && channel <= 13) ? _channelActivity[channel] : 0;
    }

private:
    // Sixty-four, not the two hundred this was. Two hundred rows cost 11.6 KB
    // of the board's static RAM -- by far the largest thing it owned -- and
    // bought history depth the black box now keeps in flash instead: the LOG
    // screen scrolls out of these rows and straight into eighteen hundred
    // sightings on disk (see uiLogRow). Sixty-four is still four screens of
    // rows before the first flash read, and it gave back nearly 8 KB.
    static const uint8_t  LOG_CAP       = 64;
    static const uint8_t  WIFI_Q_CAP    = 8;
    static const uint32_t STALE_MS      = 60000;

    struct WiFiQEntry {
        uint8_t mac[6];
        int8_t  rssi;
        uint8_t channel;
        char    ssid[33];  // empty string if none (see postWiFi)
        bool    encrypted; // beacon Privacy bit; meaningless without an ssid
        bool    pwnagotchi;// ssid holds a pwnagotchi's name, not a network's
        bool    drone;     // a Remote ID beacon; ssid holds its serial, or nothing
        bool    probeResp; // a probe response, not a beacon: the karma check only (see KarmaWatch)
    };

    // WiFi mailbox (filled in IRAM, drained in loop)
    volatile WiFiQEntry _wifiQ[WIFI_Q_CAP];
    volatile uint8_t    _wifiQHead = 0;
    volatile uint8_t    _wifiQTail = 0;

    // Deauth mailbox (filled in IRAM, drained in loop) -- see
    // postDeauth()/processDeauthQ(). Separate from _wifiQ above since
    // this feeds a rolling burst-window counter, not the OUI/SSID
    // signature matcher.
    // The bar, per SENDER (2026-10-15). It used to be six frames in three
    // seconds from anyone at all, and a house with a good router tripped it
    // on its own: band steering deauths a phone to push it onto 5 GHz, and
    // two or three access points doing that add up to six in no time. A
    // tool does not look like that. aireplay sends 128 a burst, the ESP
    // deauthers and Marauder hundreds a second, nearly all of them to the
    // broadcast address, which a router almost never deauths. So: twelve
    // frames in the window from ONE transmitter, or six of them to
    // broadcast, and disassociation frames count alongside deauths since
    // the same tools send both. The Pwnagotchi's few targeted frames stay
    // under this on purpose; its own beacon is the better tell.
    static const uint8_t  DEAUTH_Q_CAP       = 8;
    static const uint8_t  DEAUTH_THRESHOLD   = 12;     // frames from one sender within...
    static const uint8_t  DEAUTH_BCAST       = 6;      // ...or this many of them to broadcast...
    static const uint32_t DEAUTH_WINDOW_MS   = 3000;   // ...this window...
    static const uint32_t DEAUTH_COOLDOWN_MS = 15000;  // ...then this long before re-firing.
    static const uint8_t  DEAUTH_SENDERS     = 4;      // transmitters tracked at once
    // A "deauth all" tool spoofs each target network as the sender, so with
    // five or more networks on the channel no single slot fills. This many
    // broadcast frames in the window from any mix of senders is a flood too.
    // Routers almost never deauth broadcast, so it is a high bar.
    static const uint8_t  DEAUTH_BCAST_ALL   = 24;
    struct DeauthQEntry {
        uint8_t mac[6];
        int8_t  rssi;
        uint8_t channel;
        bool    bcast;      // addressed to ff:ff:ff:ff:ff:ff
    };
    struct DeauthSender {
        uint8_t  mac[6];
        uint32_t winStart;
        uint8_t  count, bcastCount;
    };
    // ---- Evil-twin / rogue-AP tracking --------------------------
    // First BSSID seen beaconing each SSID, with the security posture it
    // advertised. A later beacon for that SSID from different hardware
    // *and* disagreeing about encryption is flagged EVILTWIN.
    //
    // The encryption mismatch is the real test, and it exists because
    // the obvious one doesn't work. "Same SSID, different BSSID" is not
    // a rogue -- it is also every mesh network and every dual-band AP,
    // and confirmed on a real mesh here it fires constantly. Even "same
    // SSID, different OUI" over-fires, because vendors ship across
    // several OUI blocks.
    //
    // What a mesh never does is disagree with itself about security:
    // every node on one SSID advertises the same Privacy bit. An evil
    // twin usually must disagree -- cloning a WPA network without the
    // key gets an attacker nothing, so the practical attack is an open
    // twin of an encrypted network, which is exactly what a captive
    // "evil portal" is.
    //
    // The cost, stated plainly: an attacker who advertises matching
    // encryption walks past this. That attacker also can't complete a
    // handshake, so it's a much rarer attack than the one this catches.
    //
    // Fixed table, oldest-evicted -- an unbounded map of every SSID in
    // range is exactly the kind of growth that crashed the BLE path.
    static const uint8_t  AP_CAP = 24;
    struct ApEntry {
        char    ssid[33];
        uint8_t bssid[6];
        bool    encrypted;
    };
    ApEntry  _aps[AP_CAP];
    uint8_t  _apCount = 0;
    uint8_t  _apNext  = 0;          // round-robin eviction cursor
    char     _homeSsid[33] = "";
    uint32_t _homeSeenMs = 0;
    HomeAps::Set _homeAps;
    // Returns true if this beacon looks like an evil twin of an SSID
    // already on file. Records the SSID on first sighting.
    bool noteApBeacon(const uint8_t* bssid, const char* ssid, bool encrypted);

    volatile DeauthQEntry _deauthQ[DEAUTH_Q_CAP];
    volatile uint8_t      _deauthQHead = 0;
    volatile uint8_t      _deauthQTail = 0;
    DeauthSender _deauthSenders[DEAUTH_SENDERS] = {};
    uint32_t _deauthLastFireMs = 0;     // 0 = never fired
    uint32_t _deauthAllStart = 0;       // the any-sender broadcast window
    uint8_t  _deauthAllBcast = 0;

    // Watched target -- see the public watchBle()/watchWifi() section
    // above.
    static const uint32_t WATCH_COOLDOWN_MS = 30000;
    WatchKind _watchKind = WatchKind::NONE;
    uint8_t   _watchMac[6] = {0};
    char      _watchLabel[24] = "";
    uint32_t  _watchLastHitMs = 0;
    bool      _watchHitFlag   = false;
    void checkWatchWifi(const uint8_t* mac, int8_t rssi);   // called from processWiFiQ()

    // Watch RSSI history ring buffer -- see watchRssiCount()/watchRssiAt()
    // above. 40 samples at the ~2s sample throttle is a bit over a
    // minute of trend, plenty for "closer or farther" at a glance;
    // costs 40 bytes of RAM.
    static const uint8_t  WATCH_RSSI_CAP       = 40;
    static const uint32_t WATCH_RSSI_SAMPLE_MS = 2000;
    int8_t   _watchRssiHist[WATCH_RSSI_CAP] = {0};
    uint8_t  _watchRssiHead  = 0;
    uint8_t  _watchRssiCount = 0;
    uint32_t _watchRssiLastMs = 0;
    void recordWatchRssi(int8_t rssi);

    // Hunt target -- see the public huntBle()/huntWifi() section above.
    // Deliberately a whole separate mac/label/history from the watch
    // fields above rather than reusing them, so HUNT and WATCH can
    // point at two different devices at once. checkHuntWifi() is called
    // from processWiFiQ() the same way checkWatchWifi() is.
    WatchKind _huntKind = WatchKind::NONE;
    uint8_t   _huntMac[6] = {0};
    char      _huntLabel[24] = "";
    int8_t    _huntRssiHist[WATCH_RSSI_CAP] = {0};
    uint8_t   _huntRssiHead  = 0;
    uint8_t   _huntRssiCount = 0;
    uint32_t  _huntRssiLastMs = 0;
    void checkHuntWifi(const uint8_t* mac, int8_t rssi);
    void recordHuntRssi(int8_t rssi);

    // The most recently decoded Remote ID broadcast, and whose it is.
    RemoteId::Info _rid;
    uint8_t        _ridMac[6] = {0, 0, 0, 0, 0, 0};

    // Detection log
    Detection  _log[LOG_CAP];
    uint8_t    _logCount = 0;            // number of valid entries (<= LOG_CAP)
    uint32_t   _newRows  = 0;            // rows ever pushed, for newRows()
    uint8_t    _logHead  = 0;            // next slot to write
    Detection* _latest   = nullptr;      // pointer into _log or null
    bool       _latestNew = false;       // _latest is a fresh row, not a reactivation
    volatile uint32_t _latestSeq = 0;   // see latestSeq(); written on the radio tasks
    DetectionType _lastAlertType = DetectionType::UNKNOWN;

    // Live counters (one per DetectionType)
    uint16_t _typeCounts[(uint8_t)DetectionType::COUNT] = {0};

    SdLog       _sd;
    Preferences _prefs;
    uint32_t    _lifetimeTotal = 0;
    // Persisted as ONE blob rather than a key per type. NVS allocates in
    // 32-byte entries, so 14 separate uint32 keys would burn 14 entries
    // where the whole array fits in three, and it means one write per
    // detection instead of one per type.
    uint32_t    _lifetimeByType[(uint8_t)DetectionType::COUNT] = {0};
    bool        _lifetimeDirty   = false;   // counted since the last write
    // Detections waiting for their SD line. pushLog runs on the Bluetooth
    // host task, and an SD append (open, write, close) does not belong
    // there any more than the flash writes did; loop() writes them, one a
    // frame. A burst past eight loses log lines, never detections.
    static const uint8_t SD_Q_CAP = 8;
    Detection        _sdQ[SD_Q_CAP];
    volatile uint8_t _sdQHead = 0, _sdQTail = 0;

    // Sightings owed to the black box. Not the Detection itself: the entry
    // is read back from the log when it is written, a second and a half
    // later, so the name an active scan's reply brings is on it. Filled from
    // the host task and loop() both, so under a lock; drained by loop().
    struct BlackBoxQ { uint8_t mac[6]; DetectionType type; bool again; uint32_t ms; };
    static const uint8_t BB_Q_CAP = 16;
    BlackBoxQ _bbQ[BB_Q_CAP];
    uint8_t   _bbQHead = 0, _bbQTail = 0;
    void queueBlackBox(const Detection& d, bool again);
    void drainBlackBox(uint32_t now);
    uint32_t    _lifetimeSavedMs = 0;
    void        saveLifetime(uint32_t now); // from loop()
    void        saveLifetimeByType();

    // Promiscuous mode only ever receives on whatever channel the
    // radio is currently tuned to — without actively hopping, the
    // sniffer stays parked on one channel and misses anything
    // transmitting on the other 12. See hopChannel().
    uint8_t     _wifiChannel = 1;
    uint32_t    _lastHopMs   = 0;
    uint16_t    _dwellMs     = 300;   // how long this channel gets, set on arrival
    SpamWatch   _spam;
    uint16_t    _newBle[SpamWatch::TYPES] = {0};   // new Bluetooth rows by type, counted in pushLog

    // Index 1..13; 0 is unused. Fed from every captured mgmt/data
    // frame in processWiFiQ() (not just ones that match a known
    // signature) so it reflects real ambient channel activity, then
    // decayed over time in loop().
    uint8_t     _channelActivity[14] = {0};
    uint32_t    _channelLastMs[14]   = {0};

    void pushLog(const Detection& d);
    void processWiFiQ();
    void processDeauthQ();
    void expireStale();
    void resumeAgeing();     // give active rows back the time the radios were away
    void hopChannel();
#if SQW_WIFI_5G
    bool start5(uint32_t now);
    bool hop5(uint32_t now);
#endif
    void decayChannelActivity();
};
