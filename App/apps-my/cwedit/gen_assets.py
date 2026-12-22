#!/usr/bin/env python3
# CW Edit assets: the configuration-proxy descriptor (target: CW Contact's
# mutable message block), texts and the multi-tap key map.
#
#   ./gen_assets.py cwedit_assets.bin cwedit_assets.h
import os, struct, sys
sys.dont_write_bytecode = True
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from app_assets import Assets, cdefine

PROXY_MAGIC = cdefine("app_config_proxy.h", "APP_CONFIG_PROXY_MAGIC")
PROFILE_MAGIC = cdefine("cwcontact_profile.h", "CWC_PROFILE_MAGIC")
PROFILE_LEN = cdefine("cwcontact_profile.h", "CWC_PROFILE_LEN")
TARGET = b"CW Contact"

# app_config_proxy_t: magic, padded target name, target asset offset/length,
# reserved byte, then the marker expected at the target offset.
proxy = struct.pack("<I16sHBBI", PROXY_MAGIC, TARGET.ljust(16, b"\0"),
                    0, PROFILE_LEN, 0, PROFILE_MAGIC)
if len(proxy) != 28:
    raise ValueError("configuration proxy descriptor layout changed")

TITLE = "CW EDIT"
a = Assets("CWEDIT")
a.prefix("CFG_PROXY", proxy)
a.text("T_TITLE", TITLE)
a.const("T_TITLE_CHARS", len(TITLE))
a.text("T_H1", "MENU SAVE  EXIT QUIT")
a.text("T_H2", "F DEL  UP/DN MOVE")
a.text("T_MISS1", "NO CW CONTACT")
a.text("T_MISS2", "UPDATE REQUIRED")
# Multi-tap keys: letters first, the digit last (Morse has A-Z, 0-9 and /).
KEYS = [" 0", "1/", "ABC2", "DEF3", "GHI4", "JKL5", "MNO6", "PQRS7", "TUV8", "WXYZ9"]
a.raw("KEYMAP", b"".join(k.encode("ascii").ljust(6, b"\0") for k in KEYS))
a.const("KEYMAP_STRIDE", 6)
a.main()
