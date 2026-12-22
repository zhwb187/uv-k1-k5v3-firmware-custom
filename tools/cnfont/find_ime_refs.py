import re, struct, sys
sys.stdout.reconfigure(encoding='utf-8')
fw = "C:/F/无线电/泉盛/F4HWN/固件/20261023-F4HWN v6.3.0 CN 白头佬汉化版/只刷机可不关注此目录/白头佬 v6.3.0 CN 汉化版固件-可单独选用/频道名称显示大字体/f4hwn.fusion.bin"
data = open(fw, 'rb').read()
asm = open("C:/Users/Administrator/AppData/Local/Temp/cnfw.asm", encoding='utf-8', errors='replace').read().split("\n")

# 1. pool words whose VALUE points at the table of pinyin-group pointers (0x0801ab74..0x0801ab88)
pool = {}
for off in range(0, len(data) - 3, 4):
    v = struct.unpack_from('<I', data, off)[0]
    if 0x0801ab70 <= v <= 0x0801ab90:
        pool[off] = v
print("pool words pointing at the pinyin-group table:", {hex(k): hex(v) for k, v in pool.items()})

# 2. instructions that load those pool words, and the function they sit in
pat = re.compile(r'^\s*([0-9a-f]+):\s')
fs = None
for ln in asm:
    m = pat.match(ln)
    if not m:
        continue
    a = int(m.group(1), 16)
    if 'push' in ln and 'lr' in ln:
        fs = a
    mm = re.search(r'@\s*\(0x([0-9a-f]+)', ln)
    if 'ldr' in ln and mm and int(mm.group(1), 16) in pool:
        print("load at %x (function starts %x): %s" % (a, fs or 0, ln.strip()[:60]))
