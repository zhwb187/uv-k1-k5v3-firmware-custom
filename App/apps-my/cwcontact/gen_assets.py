#!/usr/bin/env python3
# CW Contact read-only assets: texts, Morse table.
#
#   ./gen_assets.py cwcontact_assets.bin cwcontact_assets.h
import os, sys
sys.dont_write_bytecode = True
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import struct
from app_assets import Assets, cdefine

MAGIC = cdefine("cwcontact_profile.h", "CWC_PROFILE_MAGIC")
PLEN = cdefine("cwcontact_profile.h", "CWC_PROFILE_LEN")
MSG_MAX = cdefine("cwcontact_profile.h", "CWC_MSG_MAX")
DEFAULT = b"CQ CQ CQ DE TEST K"    # shipped message; CW Contact swaps it for the callsign form (DEF_MSG)

TITLE = "CW CONTACT"
a = Assets("CWCONTACT")
profile = struct.pack("<IB3x", MAGIC, len(DEFAULT)) + DEFAULT.ljust(MSG_MAX, b" ")
if len(profile) != PLEN:
    raise ValueError("CW profile layout changed")
a.prefix("F_PROFILE", profile)
a.text("T_TITLE", TITLE)
a.const("T_TITLE_CHARS", len(TITLE))
a.text("T_TX", "TX ")
a.text("T_RX", "RX")
a.text("T_STBY", "STBY")
a.text("T_TXCW", "TX CW")
a.text("T_TXVOICE", "TX VOICE")
a.text("T_WPM", "WPM ")
a.text("T_SUB", "SUB")
a.text("T_NOSUB", "NO SUB")
a.text("T_TX_OFF", "TX OFF")
a.text("T_H_RX", "MENU CW 0 EDIT PTT VOICE")
a.text("T_H_CW", "MENU STOP")
a.text("T_NOEDIT", "NO CW EDIT")
# Sentinel-prefixed Morse (leading 1, then elements MSB-first: 0 dit, 1 dah):
# A..Z, then 0..9, then '/'.
a.u8("MORSE", [0x05,0x18,0x1A,0x0C,0x02,0x12,0x0E,0x10,0x04,0x17,0x0D,0x14,0x07,
               0x06,0x0F,0x16,0x1D,0x0A,0x08,0x03,0x09,0x11,0x0B,0x19,0x1B,0x1C,
               0x3F,0x2F,0x27,0x23,0x21,0x20,0x30,0x38,0x3C,0x3E,
               0x32])
a.main()
