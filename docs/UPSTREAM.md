# Upstream sync log

MuleSkin forked [SquachWatch-CYD](https://github.com/skizzophrenic/SquachWatch-CYD)
at **v1.28.0**. This file records, for each upstream release since then, what
came across, in which commit, and what was left out on purpose -- so the next
sync starts from the first release not marked done, and nothing gets ported
twice or missed.

Check what's new upstream:

```sh
gh release list -R skizzophrenic/SquachWatch-CYD -L 10
gh release view v1.50.0 -R skizzophrenic/SquachWatch-CYD   # its notes
```

When you port, add the commit to that release's row and move anything you
decide against to **Never porting** (or the row's notes) with the reason.

## Status by release

| Upstream | Status | MuleSkin commits | Notes |
|---|---|---|---|
| v1.29.0, v1.30.0 | not recorded | -- | No port commit names them. Check their notes before assuming they're in. |
| v1.31.0 – v1.36.0 | done | 5d39c30 (+ boards in 0d3a22e) | GPS/WARDRIVE on `cyd-gps` only; the emulator GPS replay and main-screen GPS label not ported. |
| v1.37.0 – v1.40.0 | done | d577a3f, 53ce1f5 | MuleSkin keeps its own FMDN, SmartTag and separated-only DULT checks. |
| v1.41.0 – v1.49.0 | done | 33d2d73, e96849d, 6c24a90, 0d3a22e, d1b5186, 9075908, 46e4422, bc84783, 7d084bb, 923d7ef, c548641, 0e99a5c, 5738fa6 | Tab5: upstream's mascot screens, its Tab5 engine and the web emulator's DEMO left out. Cardputer EXT SCREEN not ported. |
| v1.50.0 "Roll With It" (2026-11-22) | done | 52be162, 22b5fab, 489fb2d | LISTENER is 21 here (MOTION had 20). The Trail drawn into MuleSkin's card, not upstream's replacement card. AUTO UPLOAD at HOME, not on the charger. Mascot content and the skins left out: see below. |
| v1.51.0 "Let It Snow" (2026-11-26), v1.51.1 "Bad Touch" (2026-11-30) | done | 6678b15, d140b00, 0b0e3bb, 7a1d819, 2c1a0b4, fc85bde, 0c0e4b4, cb5c5dd, 4de72d0, 212174b, af6418f, d676fc7, fb66467, 458fabb, e174c3b | The fixes and small features are in (v3.17.0). After it: the MORE INFO card, drawn in MuleSkin's window with no alert skins; the Tab5 SCREEN CHECK and Monster C5; the flasher's ?lab=1 ordering; the three boards, build from source. SCAN.LOG not ported: MuleSkin removed SCAN (b112ebb). The December look is mascot content. |

## v1.50.0, how it came across

Ported (v3.16.0):

- The signatures: dashcams, fleet cameras, hidden-camera setup hotspots,
  Wyze, SimpliSafe, Rokid and Vuzix, and Cradlepoint / Sierra AirLink at
  AXON LOW (set 3 of the rules had left them out; at LOW they log without
  alerting unless ALERT FILTER lets LOW through, which answers the reason).
- LISTENER, off by default -- numbered 21, since MuleSkin's MOTION is 20.
- AirTags: Proximity Pairing only with the AirTag's model (the AirPods
  fix), the nearby frame, and the owner state on the card (WITH OWNER /
  AWAY / NOT SET UP), read through MuleSkin's own trackerVerdict().
- Flock and ShotSpotter info text. (The LoRaWAN icon fix was already here.)
- The Trail: places.h and trail.h as upstream wrote them; on the card as a
  verdict in the banner line, a stops line, a signal ladder and the owner
  in the readout -- MuleSkin's card keeps its shape rather than being
  replaced. Catches queue behind an open card; holding a LOG row opens the
  card (with WATCH where SNOOZE is, since the card replaces the panel that
  had it).
- WARDRIVE page (CYD GPS builds), the web flasher's UPLOAD TO WIGLE and
  SEND KEY, `WIGLEKEY`, and the on-board upload on the T-Deck Plus and the
  Freenove S3 GPS builds. AUTO UPLOAD runs at HOME (main screen, idle, the
  home network heard): these boards cannot tell a charger from a full cell,
  which is what upstream waits for.

Left out on purpose (moved to Never porting): random encounters, the d20,
FIELD JOURNAL, FREE ROLL, the Mimic, Squachy's walk-off fix, the alert card's
eleven OS-window skins and the DU5K theme, Network Goblin Scout.

## v1.51.0 and v1.51.1, how they came across

Ported (v3.17.0):

- Cradlepoint and Sierra AirLink out of AXON again (#167): at LOW they still
  read as body cameras on the screens and in the counts.
- Meshtastic channels with 32-byte keys open (AES-256-CTR). MuleSkin does not
  send on Meshtastic, so the send half of #150 has nothing to land on.
- ShortTurbo, MediumTurbo and LongTurbo on the US table (#156, with
  upstream's slot fix), and a test that checks every US row's slot.
- HUMAN SENSING on a board with no PSRAM restarts without Bluetooth (#175).
  Only for the screen: SENSE ARM, which upstream does not have, does not
  restart, since it would restart again every time the arm yields the radio.
- The alert pile: waiting cards get 4 s, and SKIP +N clears it. MuleSkin's
  chip became a tap target, as upstream's is.
- The flasher sets the clock and zone after every finished install, zone
  first.
- TERMINAL MODE rows open the device's card, and the TIME heading is no
  longer under the gear's tap box.
- The T-Deck's trackball goes to the stop that way on the screen.
- Tab5 and CrowPanel 7in: always rotation 0, no rotate control.

Boards, build-from-source as upstream's are, never run on a board here and
not on the flasher (in extra-builds CI):

- Waveshare ESP32-C5-Touch-LCD-3.5, `ws-c5-35` and `ws-c5-35-gps` (fb66467):
  built as the Waveshare 2.8" plus WS_C5_35 -- the CH32 helper driver takes
  the 3.5"'s pins and power-up, upstream's FT6336 driver and LC76G I2C GPS,
  the AXP2101 battery on MuleSkin's two battery readouts. Left out: the
  speaker (no sound layer), the BOOT button (as the 2.8"), SquachMesh, WiGLE
  upload. USB CDC console, not upstream's UART. docs/WAVESHARE-C5-35.md.
- ESP32-32E 2.8in (E32R28T), `cyd-e32r28t` (458fabb): cyd-ili9341 plus the
  Freenove divider reader on GPIO34, keeping its NONE under 2.5 V; the
  flasher's board finder sends E32R28 to the ILI9341 build. docs/E32R28T.md.
- MeowKit-S3, `meowkit` (e174c3b): upstream's board glue less the amp and
  the DMA resync, the joystick on the T-Deck cursor going by direction, the
  first-boot clean-up run after MuleSkin's own NVS move. Left out: the
  speaker, the DMA frame push (pushSprite, as on every S3 here), the
  flash_known entry (that table is this owner's boards). docs/MEOWKIT.md.

Already true here: Sonos over Bluetooth said Sonos; the console line was
600 characters, not 48; the T-Deck's CHARGE MODE already dimmed; the Tab5's
WiFi scan was already passive; a tracker's OWNER line already shows on both
of MuleSkin's card layouts; the Freenove S3 2.8in panel already ran at 40 MHz.

Ported after v3.17.0:

- Tab5: the SCREEN CHECK (upstream 0c579d9, 20a74db; here 4de72d0) -- tap the box (a miss runs the
  five-target calibration), then "right way up?" turns the picture and the
  touch half a turn; both escape hatches redo the whole check. Fitted to
  MuleSkin's rotation 0 (cb5c5dd): the half turn is Tab5Panel's, apart from
  screenRotation, which is where upstream's a9974aa also ended up. One
  addition: the touch fit turns with the picture, so a calibrated chip in
  another frame still lines up after the turn (include/tab5_flip.h).
- Tab5: HUMAN SENSING on a Monster C5 on the M5-Bus (here 212174b; v1.50.0's 52c1c44,
  only its Tab5 part; SCAN.LOG is the rest of that commit). Found at boot,
  VITALS included, the radio's badge on every sensing page, the real band.
  Adapted: MuleSkin never carried upstream's Tab5 sensing through its own C6
  (sense_tab5.cpp's C6 half, ui_sensing_tab5.cpp), so the engine here is
  Monster-only, drawn on MuleSkin's own sensing screens at 640x360; no
  Monster, no sensing. The badge carries the firmware (upstream's RADIO tab
  is part of its Tab5 screens). Upstream's "skip the C6 update prompt" is
  for a sensing-update offer MuleSkin does not have; the RADIO UPDATE prompt
  is the detector's and stays. SENSE ARM is hidden on the Tab5. Upstream's
  C6 sensing came in v1.47-v1.49 and was left out then (that row's notes);
  it would need the Tab5 build to join networks first.

- The MORE INFO card (af6418f): a banner in the kind's two colours with the
  name and a SURE / LIKELY / MAYBE pill, a headline, WHY, the description
  paged behind MORE, a TIP, and SEEN / PLACES / FIRST / FOLLOWING tiles from
  the LOG row. It replaces how a detection's INFO page draws, not the panel:
  it sits in the old panel's purple frame with MuleSkin's own [ BACK ]
  [ MORE ] [ GOT IT ] buttons, the names in MuleSkin's Orbitron headline face
  (a new SM size from gen_headline_font.py, not upstream's Bangers SM), and
  is centred at 480x320 on the Tab5 and the 7in rather than filling them.
  There are no alert skins here, so it is always the card on its own. The
  RSSI primer and the compact boards (StickS3, Cardputer) keep the old panel,
  as upstream's small boards do. On an alert, BACK goes back to the alert
  card (upstream closes the alert on either); GOT IT closes it.
- Its lines come from tools/card_text.json through tools/gen_card_text.py,
  as upstream's do, with MOTION's type row and lines for MuleSkin's own device
  pages (NEOLOGY, KAPSCH, FCD-1608, the CCTV makers, the LISTENER speakers),
  FLEET ROUTER dropped (not a page here), and the pages keyed by type as well
  as title (MOTOROLA is a page under both ALPR and CAMERA). The generator
  checks the JSON against state.h's enum and every device_info.cpp page.
- The pill is the LOG row's confidence (MuleSkin's own trackerVerdict(),
  FMDN, SmartTag and DULT grading feed it unchanged), or the alert's own when
  the LOG has no row. The card is built by InfoCard::make() and
  fillHistory() and shown with feed(), so SCAN.LOG can open the same card
  with its alert's confidence.
- The reworded explanations where MuleSkin's text was still upstream's old
  one: UNKNOWN, SKIMMER, AIRTAG, DRONE, TILE, RING, and the DEAUTHER, FLOCK
  CAMERA, FLOCK HOTSPOT, GENETEC and HIKVISION pages. MuleSkin's own FLOCK
  and AXON paragraphs stay.
- Not taken: upstream's paging of the old panel on every non-compact panel,
  since only the primer draws it there now and it fits.

- The flasher's ?lab=1 ordering (d676fc7): TEST BUILDS first in the list,
  and &board= picks that board's test build. MuleSkin's picker is a plain
  list, so the released builds stay below rather than folding away.

Still open (ported later or moved to Never porting, each with its reason):

- The guessed-clock rule (seven power-ons): upstream wants it for the
  December look. MuleSkin has nothing that needs it yet.

Left out on purpose (moved to Never porting): the December look and the
HOLIDAY MODE card, SEASONAL and XMAS; the 20 redrawn detection icons.

## Never porting

- **SCAN.LOG and RESULTS.LOG** (v1.51.0): a redraw of the SCAN screens, which
  MuleSkin removed on purpose in b112ebb (the SCAN button, the BLE/WiFi
  picker, the raw scan screen and the raw BLE scan behind it).
- **The squad mesh (SquachMesh)** and anything that rides on it.
- **The Squachy mascot's scenes and screens**: MuleSkin's main screen, splash
  and look are its own (docs/MULESKINWARE-AESTHETIC.md). That takes v1.50.0's
  random encounters, d20, FIELD JOURNAL, FREE ROLL and the Mimic with it,
  and the walk-off fix for a Squachy MuleSkin does not draw.
- **v1.50.0's alert card skins and the DU5K theme**: an OS-window look over
  the card. MuleSkin's card has its own look; the Trail went into it instead.
- **Network Goblin Scout** (v1.50.0): its goblins arrive over SquachMesh.
- **v1.51.0's December look**: snow, lights and a Santa hat over Squachy's
  outfits, the HOLIDAY MODE card, SEASONAL and the XMAS console command.
  Mascot content; MuleSkin's main screen is its own.
- **v1.51.1's 20 redrawn detection icons** (type_icons_art.h): MuleSkin
  draws its own in its own style (theme.cpp).
- The C5 async frame push's keyboard-flicker fix (#52) and the CALIBRATE
  TOUCH white-screen fix: MuleSkin has no counterpart of either.
- Upstream's DMA frame push on the T-Deck Plus (09744c1) and the Marauder V8
  (3fdf8bf, with its battery lamp): MuleSkin pushes with pushSprite.
