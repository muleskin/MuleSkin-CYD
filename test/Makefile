# MuleSkin-CYD — host tests.
#
# The firmware's decoders are pure arithmetic over byte buffers with no
# radio behind them, which means they can be tested on a desktop against
# hand-built packets. That is worth doing precisely because the
# alternative is standing in a field with a drone: an endianness slip in
# a coordinate field produces a plausible-looking wrong answer, not a
# crash, and nothing on the device would ever tell you.
#
#   make          # build and run everything
#   make clean
#
# Include path mirrors sim/Makefile: the sim directory comes first so
# <Arduino.h> and friends resolve to its shims rather than to an ESP32
# core that is not installed on a build machine.

SRC  := ../src
INC  := ../include
SIM  := ../sim
OUT  := out

CXX      ?= g++
CXXFLAGS := -std=c++17 -O1 -g -Wall -Wextra -Wno-unused-parameter \
            -I$(SIM) -I$(INC)
# MinGW (Windows) compilers: the POSIX bits its runtime lacks (see ../sim/win_compat.h).
ifneq ($(findstring mingw,$(shell $(CXX) -dumpmachine)),)
CXXFLAGS += -include $(SIM)/win_compat.h
endif

TESTS := remote_id_test ibeacon_test signatures_test emitter_roundtrip_test ignore_list_test hacker_test pwnagotchi_test shim_fidelity_test qwerty_test device_info_test security_test blackbox_test hunt_test bgretire_test autoquiet_test framepush_test touchfit_test logindex_test dex_test regulars_test spam_test gnss_test wigle_test wardrive_test wardrive_seen_test lora_survey_test lora_msgs_test lora_json_test lora_feed_test lora_airtime_test lora_ident_test lora_enrich_test lora_channels_test lora_nodes_test lora_crypto_test lora_meshtastic_test lora_meshcore_test lora_lorawan_test lora_ham_test version_test auto_time_test radar_blip_test night_mode_test tracker_follow_test today_test sig_extra_test push_queue_test muleskin_art_test karma_watch_test tracker_verdict_test away_days_test home_aps_test sd_row_test myalerts_test lora_opalert_test sense_motion_test tab5_wire_test tab5_flip_test sense_monster_test places_test info_card_test

# Only the units under test get linked in. Pulling the whole firmware
# would drag in TFT_eSPI, NimBLE and the UI, and a test that needs a
# display driver to check a coordinate is not a test anybody runs.
remote_id_test_SRCS          := $(SRC)/remote_id.cpp
ibeacon_test_SRCS            := $(SRC)/signatures.cpp
signatures_test_SRCS         := $(SRC)/signatures.cpp
emitter_roundtrip_test_SRCS  := $(SRC)/remote_id.cpp
ignore_list_test_SRCS        := $(SRC)/ignore_list.cpp
myalerts_test_SRCS           := $(SRC)/my_alerts.cpp
hacker_test_SRCS             := $(SRC)/signatures.cpp
pwnagotchi_test_SRCS         := $(SRC)/signatures.cpp
qwerty_test_SRCS             := $(SRC)/qwerty.cpp
# PUSH ALERTS: which alerts go, and when a batch is sent.
push_queue_test_SRCS         := $(SRC)/push_queue.cpp
# The MuleSkin artwork, decoded row by row from its Huffman coding.
muleskin_art_test_SRCS       := $(SRC)/muleskin_art.cpp
# One BSSID under many network names: a karma AP.
karma_watch_test_SRCS        := $(SRC)/karma_watch.cpp
# Trackers from their raw adverts, captured and built (tracker_adverts.txt).
tracker_verdict_test_SRCS    := $(SRC)/signatures.cpp
# "Near you on N days", counted only away from home.
away_days_test_SRCS          := $(SRC)/away_days.cpp
home_aps_test_SRCS           := $(SRC)/home_aps.cpp
# The pages against the signature tables and the emulator's profiles.
device_info_test_SRCS        := $(SRC)/device_info.cpp $(SRC)/signatures.cpp
# The lock's arithmetic, through the sim's Preferences shim.
security_test_SRCS           := $(SRC)/security.cpp $(SRC)/ignore_list.cpp
# The rings, on the emulator's RAM flash. The two clock calls it makes are
# stubbed in the test.
blackbox_test_SRCS           := $(SRC)/blackbox.cpp
blackbox_test_FLAGS          := -DBLACKBOX_TEST
# One LOG row per device, over the same RAM flash.
logindex_test_SRCS           := $(SRC)/blackbox.cpp $(SRC)/log_index.cpp
# The DEX's cards and the record, through the Preferences shim; the clock is stubbed.
dex_test_SRCS                := $(SRC)/dex.cpp $(SIM)/detection_sim.cpp $(SRC)/remote_id.cpp $(SRC)/places.cpp
# The neighbours table; the clock is stubbed.
regulars_test_SRCS           := $(SRC)/regulars.cpp
# Places, and the trail over them (trail.h is header-only); the AirTag
# checks come along for the last suite.
places_test_SRCS             := $(SRC)/places.cpp $(SRC)/signatures.cpp
# The MORE INFO card: its lines per type and page, the pill and the tiles.
info_card_test_SRCS          := $(SRC)/info_card_logic.cpp $(SRC)/device_info.cpp $(SRC)/places.cpp
# The card: winnable, and it keeps what it earned. The clock is stubbed in
# the test; the engine comes along for its lifetime counts.
# An unfinished egg hunt, through the settings store. Theme and Clock are
# stubbed in the test; settings.cpp only calls a handful of each.
autoquiet_test_SRCS       := $(SIM)/detection_sim.cpp $(SRC)/remote_id.cpp $(SRC)/places.cpp
bgretire_test_SRCS := $(SRC)/settings.cpp
hunt_test_SRCS               := $(SRC)/settings.cpp
# Header-only, both: the colour arithmetic the overlapped frame push
# builds its table from is inline in frame_push.h, and the shim under
# test IS sim/TFT_eSPI.h.
framepush_test_SRCS          :=
shim_fidelity_test_SRCS      :=
# The touch mapping is plain arithmetic in touch_fit.h.
touchfit_test_SRCS           :=
# The flood rules are plain arithmetic in spam_watch.h.
spam_test_SRCS               :=
# The GPS sentences, and the WiGLE file with the WiFi security it writes.
gnss_test_SRCS               := $(SRC)/gnss.cpp
# The SD log's file name and row (from upstream SquachWatch v1.36.0).
sd_row_test_SRCS             := $(SRC)/sd_row.cpp
wigle_test_SRCS              := $(SRC)/wardrive_fmt.cpp $(SRC)/wifi_auth.cpp
# Wardrive capture and storage, on the emulator's RAM flash.
wardrive_test_SRCS           := $(SRC)/wardrive.cpp $(SRC)/gnss.cpp
# The CYD GPS builds' 256-entry repeat table; the file is empty without CYD_GPS.
wardrive_seen_test_SRCS      := $(SRC)/wardrive_seen.cpp
wardrive_seen_test_FLAGS     := -DCYD_GPS=1
# The LoRa decoders' AES, SHA-256, CMAC, HMAC and CRCs, against published vectors.
lora_crypto_test_SRCS        := $(SRC)/lora_crypto.cpp
# Meshtastic: the header, the channel hashes, the cipher round trip, the payloads.
lora_meshtastic_test_SRCS    := $(SRC)/lora_meshtastic.cpp $(SRC)/lora_crypto.cpp
# MeshCore: the frame, adverts, the Public and hashtag channels' seal, traces.
lora_meshcore_test_SRCS      := $(SRC)/lora_meshcore.cpp $(SRC)/lora_crypto.cpp
# LoRaWAN: the envelope, the registry, MAC commands, the MIC and cipher on a published vector, the beacon.
lora_lorawan_test_SRCS       := $(SRC)/lora_lorawan.cpp $(SRC)/lora_crypto.cpp
lora_opalert_test_SRCS       := $(SRC)/lora_opalert.cpp $(SRC)/lora_lorawan.cpp $(SRC)/lora_crypto.cpp
lora_opalert_test_SRCS       := $(SRC)/lora_opalert.cpp $(SRC)/lora_lorawan.cpp $(SRC)/lora_crypto.cpp
# LoRa APRS, MeshCom and FANET: plaintext, so every field is a coordinate that must land where it says.
lora_ham_test_SRCS           := $(SRC)/lora_aprs.cpp $(SRC)/lora_fanet.cpp $(SRC)/lora_crypto.cpp
# The channel list across a reboot, through the settings store and the
# Preferences shim's real file. Theme and Clock are stubbed in the test, the
# way hunt_test does it -- settings.cpp only calls a handful of each.
lora_channels_test_SRCS      := $(SRC)/lora_channels.cpp $(SRC)/lora_meshcore.cpp $(SRC)/lora_meshtastic.cpp $(SRC)/lora_crypto.cpp $(SRC)/settings.cpp
# Time on air and the duty ceilings: the profile table's numbers, against the
# reference values in docs/LORA.md.
lora_airtime_test_SRCS       := $(SRC)/lora_pkt.cpp $(SRC)/lora_profiles.cpp $(SRC)/lora_crypto.cpp
# The offline half of node enrichment: grid squares, the DXCC prefix table and
# callsign extraction. Pure arithmetic and string work over the node row, which
# is the whole reason it is a separate file from the queue that uses it.
lora_ident_test_SRCS         := $(SRC)/lora_ident.cpp
# The queue, the cache, the request log and both response parsers, with a
# canned transport in place of the socket. The transport is the only part of
# that file a desktop cannot reach, which is why it is the only part behind a
# pointer.
lora_enrich_test_SRCS        := $(SRC)/lora_enrich.cpp $(SRC)/lora_json.cpp
# The scanner that implements the allow-list for both online sources. Its own
# test, because a fix to the escape handling has to be checkable without going
# through a response parser to reach it.
lora_json_test_SRCS          := $(SRC)/lora_json.cpp
# The MeshCore adverts feed: the parser, the allow-list, the prefix a node row
# pins down, and the ambiguous match that is the whole reason it has three
# answers. Enrich comes along for the request log and the canned transport.
lora_feed_test_SRCS          := $(SRC)/lora_feed.cpp $(SRC)/lora_enrich.cpp $(SRC)/lora_json.cpp
# The node table, fed by every decoder. The survey and the message ring come
# along because heard() feeds the survey and two of the decoders feed the ring:
# that is the point -- the DIRECT/VIA rule is decided in exactly one place and
# the survey is downstream of it, not a second copy of it.
lora_nodes_test_SRCS         := $(SRC)/lora_nodes.cpp $(SRC)/lora_classify.cpp $(SRC)/lora_pkt.cpp $(SRC)/lora_profiles.cpp $(SRC)/lora_meshtastic.cpp $(SRC)/lora_meshcore.cpp $(SRC)/lora_lorawan.cpp $(SRC)/lora_aprs.cpp $(SRC)/lora_fanet.cpp $(SRC)/lora_crypto.cpp $(SRC)/lora_survey.cpp $(SRC)/lora_msgs.cpp
# The antenna survey's arithmetic on its own: the median, the paired delta, the
# sign test and every case whose job is to say "this is not a measurement". No
# decoder and no radio -- noteDirect() takes the two numbers a reading is, which
# is the whole of what lora_nodes.cpp hands it.
lora_survey_test_SRCS        := $(SRC)/lora_survey.cpp
# The message ring: newest-first indexing over a wrap, the per-channel filter,
# and the fixed fields a long line must not run past.
lora_msgs_test_SRCS          := $(SRC)/lora_msgs.cpp
# Release versions: the comparison that decides whether a board announces an
# update, and the splash label (src/version_cmp.cpp).
version_test_SRCS            := $(SRC)/version_cmp.cpp
# AUTO TIME's schedule is header-only (include/auto_time.h).
auto_time_test_SRCS          :=
# NIGHT DIM's hours are header-only too (include/night_mode.h).
night_mode_test_SRCS         :=
# Header-only: HUMAN SENSING's MOTION address and grade, and SENSE ARM.
sense_motion_test_SRCS       :=
# Header-only: the Tab5's C6 sniff link on the wire (include/tab5_wire.h).
tab5_wire_test_SRCS          :=
# Header-only: the Tab5 SCREEN CHECK's half turn (include/tab5_flip.h).
tab5_flip_test_SRCS          :=
# Header-only: the Tab5's Monster C5 lines (include/sense_monster.h).
sense_monster_test_SRCS      :=
sense_monster_test_FLAGS     := -DSENSE_CYD_APP=1
# A tracker travelling with you is header-only too (include/tracker_follow.h).
tracker_follow_test_SRCS     :=
# TODAY's counting; the drawing and the black-box walk need a display and flash.
today_test_SRCS              :=
# Detection rules that arrive without a firmware release (signatures.cpp).
sig_extra_test_SRCS          := $(SRC)/signatures.cpp
# Where a detection sits on the radar scope (src/radar_blip.cpp).
radar_blip_test_SRCS         := $(SRC)/radar_blip.cpp

# HUMAN SENSING's chest signal (VITALS, the T-Deck and the Freenove S3s)
# through its 8-bit input (upstream SquachWatch v1.49).
TESTS += chestsig_test
chestsig_test_SRCS  := $(SRC)/sense_cyd/csi_vitals.cpp
chestsig_test_FLAGS := -DSENSE_MODEL_HOST=1

# The Waveshare C5 3.5"'s FT6336 read: a short packet is no touch, a failed
# read is retried, INT high leaves the bus alone (upstream SquachWatch
# v1.51.0's ws_c5_touch_read_test.py). The test includes the driver itself,
# against a Wire that hands out scripted packets, so nothing is linked in.
TESTS += ws_c5_touch_test
ws_c5_touch_test_SRCS  :=
ws_c5_touch_test_FLAGS := -DWS_C5_35=1 -DTFT_WIDTH=320 -DTFT_HEIGHT=480

# The firmware update's signature check (src/ota_sig.cpp), against real
# mbedtls -- only where mbedtls is installed (CI: libmbedtls-dev). Probed by
# preprocessing mbedtls_compat.h, which includes <mbedtls/version.h>.
HAVE_MBEDTLS := $(shell $(CXX) -x c++ -E $(INC)/mbedtls_compat.h >/dev/null 2>&1 && echo 1)
ifeq ($(HAVE_MBEDTLS),1)
TESTS += ota_sig_test
else
$(info ota_sig_test skipped: no mbedtls on this computer (libmbedtls-dev))
endif
ota_sig_test_SRCS            := $(SRC)/ota_sig.cpp
ota_sig_test_LIBS            := -lmbedcrypto

.PHONY: all clean
all: $(addprefix run-,$(TESTS))

$(OUT):
	@mkdir -p $(OUT)

define TEST_rule
$(OUT)/$(1): $(1).cpp $$($(1)_SRCS) | $(OUT)
	@$$(CXX) $$(CXXFLAGS) $$($(1)_FLAGS) -o $$@ $$< $$($(1)_SRCS) $$($(1)_LIBS)

.PHONY: run-$(1)
run-$(1): $(OUT)/$(1)
	@./$(OUT)/$(1)
endef

$(foreach t,$(TESTS),$(eval $(call TEST_rule,$(t))))
# Rebuilt when the driver it includes changes.
$(OUT)/ws_c5_touch_test: $(SRC)/ws_c5_touch.cpp

clean:
	@rm -rf $(OUT)

.PHONY: crypto
