#!/usr/bin/env python3
"""Extract the Chinese menu texts from the 6.3.0 CN (白头佬) firmware image.

usage: extract_cn_menu.py FIRMWARE.bin  -> prints structured tables
"""
import sys, re
sys.stdout.reconfigure(encoding='utf-8')
b = open(sys.argv[1], 'rb').read()


def dec(x):
    out = ""
    i = 0
    while i < len(x):
        if x[i] >= 0xA1 and i + 1 < len(x):
            try:
                out += x[i:i + 2].decode('gb2312'); i += 2; continue
            except Exception:
                pass
        out += chr(x[i]) if 32 <= x[i] < 127 else "·"
        i += 1
    return out


print("== item-name table, 8-byte records [id][name 6B + NUL]")
for a in range(0x1CC50, 0x1CE70, 8):
    r = b[a:a + 8]
    print("%06x id=%02x  %-10s  %s" % (a, r[0], dec(r[1:]).rstrip("·"), r.hex()))

print()
print("== NUL-separated strings 0x1AF00..0x1B520")
a = 0x1AF00
while a < 0x1B520:
    e = b.index(b'\0', a)
    s = b[a:e]
    if s:
        print("%06x %s" % (a, dec(s)))
    a = e + 1
