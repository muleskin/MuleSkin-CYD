"""Screenshot regression check: render the main screens in the emulator and
compare them with the reference images in sim/golden/.

    python sim/screens_check.py            # check (CI runs this)
    python sim/screens_check.py --update   # re-render the references, after
                                           # a change that MEANT to move pixels

Needs Pillow and a built ./muleskinsim (make -C sim). Each screen is rendered
from fresh settings -- an empty NVS directory -- with a fixed number of
warm-up frames, so the picture depends on the code and nothing else.

The comparison is not byte-for-byte, on purpose: the references are made on
one machine and checked on another (a Windows MinGW build against CI's
Linux), and a stray pixel of difference between two C libraries is not a
regression. A screen fails when more than MAX_BAD of its pixels differ by
more than PIXEL_TOL in any channel -- which a moved row, a clipped label or
a wrong colour always does. On a failure the differing pixels are written,
in red over the new render, to sim/out/diff/ (CI keeps that folder).

Screens are chosen to hold still between machines: none shows the build's
own version string (the splash does) or anything drawn from rand().
"""
import os, shutil, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
EXE = os.path.join(HERE, "muleskinsim" + (".exe" if os.name == "nt" else ""))
GOLDEN = os.path.join(HERE, "golden")
DIFF = os.path.join(HERE, "out", "diff")

PIXEL_TOL = 24       # per channel, out of 255
MAX_BAD = 0.005      # of the screen's pixels

# name, screen, extra args, extra environment
SCREENS = [
    ("settings",      "settings",   [], {}),
    ("settings-system", "settings", ["--scroll", "6"], {"MULESKINSIM_PAGE": "2"}),
    ("security",      "security",   [], {}),
    ("light",         "light",      [], {}),
    ("detfilter",     "detfilter",  [], {}),
    ("update",        "update",     [], {}),
    ("sysprops",      "sysprops",   [], {}),
    ("autoupdate",    "autoupdate", [], {}),
    ("pin",           "pin",        ["--type", "12"], {}),
    ("wifipass",      "wifipass",   [], {}),
    ("alert-flock",   "alert",      ["--alert", "1"], {}),
    ("log",           "log",        [], {}),
    # The splash: the MuleSkin artwork, decoded from its Huffman coding a row
    # at a time (src/muleskin_art.cpp) -- the one screen that draws it. It
    # prints the version, so the emulator is built with FW_VERSION=sim (CI).
    ("boot",          "boot",       [], {}),
    # The other panels: the 3.5" (480x320), the CrowPanel 7" (800x480) and
    # the Tab5 (640x360).
    # Every screen lays itself out against the panel's size, and these are
    # otherwise only ever seen on the board itself.
    ("settings-480",  "settings",   ["--size", "480x320"], {}),
    ("alert-480",     "alert",      ["--alert", "1", "--size", "480x320"], {}),
    ("log-480",       "log",        ["--size", "480x320"], {}),
    ("settings-800",  "settings",   ["--size", "800x480"], {}),
    ("alert-800",     "alert",      ["--alert", "1", "--size", "800x480"], {}),
    ("log-800",       "log",        ["--size", "800x480"], {}),
    # The Tab5 (BETA): 1280x720 drawn at 640x360 and doubled by its blit, so
    # this is the frame the app lays out.
    ("settings-640",  "settings",   ["--size", "640x360"], {}),
    ("alert-640",     "alert",      ["--alert", "1", "--size", "640x360"], {}),
    ("log-640",       "log",        ["--size", "640x360"], {}),
    # The StickS3 and the Cardputer (240x135): the compact layouts, and the
    # small alert card with its own HUNT / SNOOZE / INFO row.
    ("settings-240",  "settings",   ["--size", "240x135"], {}),
    ("alert-240",     "alert",      ["--alert", "1", "--size", "240x135"], {}),
    ("log-240",       "log",        ["--size", "240x135"], {}),
    # A long label beside a long value: PUSH ALERTS / NOT SET, the label cut
    # short so the two never overlap.
    ("settings-240-push", "settings", ["--scroll", "4", "--size", "240x135"], {"MULESKINSIM_PAGE": "3"}),
    # SNOOZE being tapped through its times: the button wears the pick and
    # the TAP AGAIN line sits above it -- on the CYD and on the small card.
    ("alert-snooze",  "alert",      ["--alert", "1"], {"MULESKINSIM_SNOOZE": "30 MIN"}),
    ("alert-snooze-240", "alert",   ["--alert", "1", "--size", "240x135"], {"MULESKINSIM_SNOOZE": "30 MIN"}),
    # The trail (upstream v1.50.0, drawn here as part of the card): an AirTag
    # heard at three stops over 25 minutes -- FOLLOWING in the banner, the
    # stops under the plate, the last minute as a ladder -- with two catches
    # waiting behind it; and a card opened by holding a LOG row, WATCH for SNOOZE.
    ("alert-trail",   "alert",      ["--alert", "6"], {"MULESKINSIM_TRAIL": "1", "MULESKINSIM_QUEUE": "2"}),
    ("alert-byhand",  "alert",      ["--alert", "6"], {"MULESKINSIM_BYHAND": "1"}),
    # TERMINAL MODE (the BORING MODE switch): the main screen as a desktop of
    # windows -- the sortable LOG with the battery in its title bar, AIR,
    # COUNTS and LATEST -- on the CYD, and the LOG alone on the StickS3 and
    # the Cardputer. Sorted by dBm on the CYD, so the heading strip's lit tab
    # and the sorted column's band are in the picture too. (Upstream v1.43.)
    ("terminal",      "clear",      [], {"MULESKINSIM_TERMINAL": "1", "MULESKINSIM_BATT": "80", "MULESKINSIM_TMSORT": "3"}),
    ("terminal-240",  "clear",      ["--size", "240x135"], {"MULESKINSIM_TERMINAL": "1", "MULESKINSIM_BATT": "80"}),
    # HUMAN SENSING (upstream v1.42-v1.49), on the emulator's pretend radio
    # (sim/sense_cyd_sim.cpp): a room someone walked through and then sat
    # still in -- the waterfall, the tiles, the MOTION graph and the PRESENCE
    # banner with its hold ring -- at 320x240 with the button bar, and on the
    # StickS3 and the Cardputer, which have none. The emulator draws the page
    # dots the T-Deck and the Freenove S3s show (SENSE_RICH_SIM).
    ("sensing",       "sensing",    [], {"MULESKINSIM_SENSE": "presence"}),
    ("sensing-240",   "sensing",    ["--size", "240x135"], {"MULESKINSIM_SENSE": "presence"}),
    # The MORE INFO card (upstream v1.51.0, in MuleSkin's window): the seeded
    # AirTag's -- the banner and pill, WHY, the TIP and the SEEN / PLACES /
    # FIRST / STAYS PUT tiles -- on the CYD; a Flock page upright (MD name,
    # font 2); MOTION's long paragraph paged behind MORE on the watch's
    # square, with no row and so no tiles; and the card centred on the 7in.
    ("info",          "log",        ["--info", "6"], {}),
    ("info-portrait", "log",        ["--info", "1", "--size", "240x320"], {}),
    ("info-paged",    "log",        ["--info", "20", "--size", "240x240"], {}),
    ("info-800",      "log",        ["--info", "6", "--size", "800x480"], {}),
]


def render(name, screen, args, env, out_dir):
    nvs = tempfile.mkdtemp(prefix="msk-nvs-")
    try:
        out = os.path.join(out_dir, name + ".png")
        # A fixed wall clock: the LOG and the title bar print the time, and
        # the computer's own would change the picture from run to run.
        e = dict(os.environ, MULESKINSIM_NVS=nvs, MULESKIN_EPOCH="1791500000", **env)
        subprocess.run([EXE, screen, out, "--frames", "8"] + args, env=e, check=True,
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, cwd=HERE)
        return out
    finally:
        shutil.rmtree(nvs, ignore_errors=True)


def compare(a_path, b_path, diff_path):
    from PIL import Image
    a = Image.open(a_path).convert("RGB")
    b = Image.open(b_path).convert("RGB")
    if a.size != b.size:
        return 1.0, "size %s vs %s" % (a.size, b.size)
    pa, pb = a.load(), b.load()
    w, h = a.size
    bad = 0
    mark = b.copy()
    pm = mark.load()
    for y in range(h):
        for x in range(w):
            ra, ga, ba = pa[x, y]
            rb, gb, bb = pb[x, y]
            if abs(ra - rb) > PIXEL_TOL or abs(ga - gb) > PIXEL_TOL or abs(ba - bb) > PIXEL_TOL:
                bad += 1
                pm[x, y] = (255, 0, 0)
    frac = bad / float(w * h)
    if frac > MAX_BAD:
        os.makedirs(os.path.dirname(diff_path), exist_ok=True)
        mark.save(diff_path)
    return frac, ""


def main():
    if not os.path.exists(EXE):
        sys.exit("no %s -- build it first: make -C sim" % EXE)
    update = "--update" in sys.argv
    if update:
        os.makedirs(GOLDEN, exist_ok=True)
        from PIL import Image
        for name, screen, args, env in SCREENS:
            out = render(name, screen, args, env, GOLDEN)
            # The emulator writes its PNGs uncompressed; the references live
            # in the repo, so they are squeezed first.
            Image.open(out).convert("RGB").save(out, optimize=True)
            print("updated", name)
        return 0
    work = tempfile.mkdtemp(prefix="msk-shots-")
    failed = []
    try:
        for name, screen, args, env in SCREENS:
            ref = os.path.join(GOLDEN, name + ".png")
            if not os.path.exists(ref):
                print("%-16s NO REFERENCE (run --update)" % name)
                failed.append(name)
                continue
            got = render(name, screen, args, env, work)
            frac, why = compare(ref, got, os.path.join(DIFF, name + ".png"))
            ok = frac <= MAX_BAD
            print("%-16s %s  %.3f%% of pixels differ%s" % (name, "ok  " if ok else "FAIL", frac * 100,
                                                          (" (" + why + ")") if why else ""))
            if not ok:
                failed.append(name)
                shutil.copy(got, os.path.join(DIFF, name + ".new.png"))
    finally:
        shutil.rmtree(work, ignore_errors=True)
    if failed:
        print("\n%d screen(s) changed: %s. If that was the point, run --update and commit sim/golden/."
              % (len(failed), ", ".join(failed)))
        return 1
    print("\nall %d screens match" % len(SCREENS))
    return 0


if __name__ == "__main__":
    sys.exit(main())
