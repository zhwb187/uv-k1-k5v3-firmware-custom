#!/usr/bin/env python3
"""APRS RX EDIT assets: only the declarative proxy to APRS RX DST's home block.

The proxy descriptor (app_config_proxy_t) names the target app, the offset and
length of its HOME block in its assets and the marker expected there. The offset
and the marker come from the target's own gen_assets.py, so they cannot drift.
"""
import importlib.util, os, struct, sys

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, ".."))
from app_assets import Assets, cdefine

spec = importlib.util.spec_from_file_location(
    "aprsrxdst_assets", os.path.join(HERE, "..", "aprsrxdst", "gen_assets.py"))
dst = importlib.util.module_from_spec(spec)
spec.loader.exec_module(dst)
blob, lines, _ = dst.a.build()
HOME_OFF, HOME_LEN = next((off, size) for name, off, size in lines if name == "HOME")

PROXY_MAGIC = cdefine("app_config_proxy.h", "APP_CONFIG_PROXY_MAGIC")
TARGET = b"APRS RX DST"                     # the target's header name (build.sh APP_NAME)
proxy = struct.pack("<I16sHBBI", PROXY_MAGIC, TARGET.ljust(16, b"\0"),
                    HOME_OFF, HOME_LEN, 0, dst.HOME_MAGIC)
if len(proxy) != 28 or HOME_LEN != 12:
    raise ValueError("configuration proxy descriptor layout changed")

a = Assets("APRSRXEDIT")
a.prefix("CFG_PROXY", proxy)
a.const("HOME_MAGIC", dst.HOME_MAGIC)
a.const("HOME_LEN", HOME_LEN)
# Fifteen position presets, numbered 1-15, chosen with PTT. 20 bytes each: latitude and
# longitude as signed 32-bit integers in 1/100 arc-minute (S and W negative,
# 0, 0 = empty), then a name of up to 10 bytes (GBK, NUL padded; empty shows the
# number). They stay at the very end of the assets, behind their marker: the CHIRP
# driver finds and rewrites them from the end of the blob (as for APRS Edit).
PRESET_COUNT = 15
PRESET_STRIDE = 20
PRESET_MAGIC = b"ARPR"
a.raw("P_MAGIC", PRESET_MAGIC)
a.raw("PRESETS", b"\0" * (PRESET_COUNT * PRESET_STRIDE))
a.const("PRESET_STRIDE", PRESET_STRIDE)
a.const("PRESET_COUNT", PRESET_COUNT)
if __name__ == "__main__":
    a.main()
