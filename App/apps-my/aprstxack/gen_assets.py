#!/usr/bin/env python3
# APRS TX ACK read-only assets: the screen texts, the fixed part of the frame and
# the configuration-proxy descriptor.
#
# The beacon content (callsign, SSID, position, path, symbol, comment) is not
# here: the proxy descriptor at asset offset 0 makes cfg_load() return the
# profile block of the "APRS TX" app, the one APRS Edit edits. Install APRS TX
# and APRS Edit next to this app. Nothing is ever written back (no cfg_save).
#
# The UI texts follow the descriptor, each padded to a multiple of 4 bytes:
# draw() reads descriptor + texts in one asset_read into a word-aligned stack
# block, so every text costs a 2-byte sp-relative add instead of a literal-pool
# load and a pool word. The frame parts are AX.25-encoded here (addresses
# shifted left, SSID bytes): the app adds the source, the path (the first 0, 1
# or 2 entries of WIDE, or ARISS alone; end-of-address bit set by the app), the
# position and the FCS.
#
#   ./gen_assets.py aprstxack_assets.bin aprstxack_assets.h
import os, struct, sys
sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, ".."))
from app_assets import Assets, cdefine
from aprs_symbols_20 import BITMAPS, BYTES_PER_ICON, CODES, WIDTH

PROXY_MAGIC = cdefine("app_config_proxy.h", "APP_CONFIG_PROXY_MAGIC")
APRS_PROFILE_MAGIC = cdefine("aprs_profile.h", "APRS_PROFILE_MAGIC")
APRS_PROFILE_LEN = cdefine("aprs_profile.h", "APRS_PROFILE_LEN")
APRS_COMMENT_MAX = cdefine("aprs_profile.h", "APRS_COMMENT_MAX")
TARGET = b"APRS TX"          # the app whose profile block is read (APRS_TX_APP_NAME)

DEST = "APZK5"                             # APZ = experimental software
WIDE = ["WIDE1-1", "WIDE2-1"]              # path n = the first n entries
ARISS = "ARISS"                            # last path: the ISS digipeater alias

TITLE = "APRS ACK"
TX_CAPS = "TRANSMIT"                       # status-bar capsule while on the air
RX_CAPS = "LISTEN"                         # status-bar capsule during the 3 s ACK window

UI = [
    ("T_TITLE",  TITLE),
    ("T_TX",     TX_CAPS),
    ("T_RX",     RX_CAPS),
    ("T_ACK",    "ACK "),
    ("T_NOACK",  "No ACK"),
    ("T_DBM",    "dBm"),
    ("T_OKS",    "ack"),
    ("T_DENIED", "TX denied"),
    ("T_NOCALL", "No profile/callsign"),
    ("T_NOEDIT", "No APRS Edit"),
    ("T_LVL",    "lvl "),
    ("T_TW",     "  tw "),
]


def addr(call, last=False):
    call, _, ssid = call.upper().partition("-")
    if not (1 <= len(call) <= 6 and call.isalnum()):
        sys.exit(f"bad AX.25 address {call!r}")
    b = bytes(ord(c) << 1 for c in call.ljust(6))
    return b + bytes([0x60 | (int(ssid or 0) << 1) | (1 if last else 0)])


# app_config_proxy_t: magic, padded target name, target asset offset (the
# profile is APRS TX's first asset block) and length, reserved byte, then the
# marker expected at the target offset.
proxy = struct.pack("<I16sHBBI", PROXY_MAGIC, TARGET.ljust(16, b"\0"),
                    0, APRS_PROFILE_LEN, 0, APRS_PROFILE_MAGIC)
if len(proxy) != 28:
    raise ValueError("configuration proxy descriptor layout changed")

a = Assets("APRSTXACK")
a.prefix("CFG_PROXY", proxy)
a.const("COMMENT_MAX", APRS_COMMENT_MAX)
ui_size = len(proxy)
for name, s in UI:
    pad = -(len(s) + 1) % 4                 # keep every offset word-aligned
    a.text(name, s + "\0" * pad)
    ui_size += len(s) + 1 + pad
a.const("UI_SIZE", ui_size)                 # descriptor + UI block read by draw()
a.const("T_TITLE_CHARS", len(TITLE))
a.const("T_TX_CHARS", len(TX_CAPS))
a.const("T_RX_CHARS", len(RX_CAPS))
a.raw("F_DEST", addr(DEST))
a.raw("F_PATH", b"".join(addr(h) for h in WIDE + [ARISS]))
a.raw("SYM_CODES", "".join(CODES).encode("ascii"))
a.raw("SYM_BITMAPS", BITMAPS)
a.const("SYM_COUNT", len(CODES))
a.const("SYM_W", WIDTH)
a.const("SYM_BYTES", BYTES_PER_ICON)
a.u8("BMP_F", [0x3e,0x7f,0x41,0x75,0x75,0x75,0x7d,0x7f,0x3e])   # F armed, as FoxHunt / FM / Beacon
# scroll marks (status bar, as APRS TX): up only, down only, both; up in bits
# 0-2 (rows hidden above), down in bits 4-6 (rows hidden below)
UP, DN = [0x04, 0x06, 0x07, 0x06, 0x04], [0x10, 0x30, 0x70, 0x30, 0x10]
a.u8("BMP_SCROLL", UP + DN + [u | d for u, d in zip(UP, DN)])
a.const("BMP_SCROLL_W", 5)
a.main()
