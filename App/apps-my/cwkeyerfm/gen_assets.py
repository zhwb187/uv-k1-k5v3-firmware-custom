#!/usr/bin/env python3
"""CW Keyer FM read-only UI assets."""

import os
import sys

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, ".."))
from app_assets import Assets

TITLE = "CW KEY FM"

a = Assets("CWKEYERFM")
a.text("T_TITLE", TITLE)
# build.sh passes the version it packs into the .app header.
a.text("T_VERSION", os.environ.get("APP_VER", "dev"))
a.text("T_READY", "RX")
a.text("T_DENIED", "TX OFF")
a.text("T_TX", "TX")
a.text("T_TXSUB", "TX SUB")     # on the air with the channel's CTCSS/DCS
a.table("T_MODE", ["STRAIGHT", "PADDLE"])
a.table("T_ORDER", ["DI-DA", "DA-DI"])
a.text("T_DBM", " dBm")
a.text("T_SPEED", "WPM ")
a.text("T_RX_PITCH", "TONE ")
a.text("T_BREAKIN", "BK ")
a.text("T_LEAD", "LEAD ")        # the silent carrier before the first mark, ms
a.text("T_XTAL", "LVL ")           # the tone level (CW Keyer shows the crystal correction here)
a.u8("BMP_F", [0x3E, 0x7F, 0x41, 0x75, 0x75, 0x75, 0x7D, 0x7F, 0x3E])
a.u8("BMP_SPEAKER", [0x1C, 0x1C, 0x3E, 0x7F, 0x00,
                     0x22, 0x1C, 0x41, 0x22, 0x1C])
# Help page (MENU): the left column (lines 1 to 6), then the right one; ""
# leaves a slot empty.
a.text("T_HELP", "HELP")
a.table("T_HELP_KEYS", [
    "0 SPEAKER", "1 MODE", "2 WPM", "3 TONE", "4 BREAK-IN", "5 ORDER",
    "6 LEVEL", "SIDE1/2 KEY", "F+ DECREASE", "PTT STRAIGHT", "7 LEAD", "",
])
a.const("T_TITLE_CHARS", len(TITLE))
a.main()
