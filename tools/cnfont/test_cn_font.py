#!/usr/bin/env python3
"""Run the firmware's own cn_font.c (cross-compiled for Cortex-M0+) in Unicorn
against the generated cnfont.bin / cnpinyin.bin and compare every glyph and
pinyin entry with the original 6.3.0 CN dump.

  python test_cn_font.py DUMP CNFONT.BIN CNPINYIN.BIN T.BIN T.SYM
(T.BIN / T.SYM: objcopy -O binary and nm output of cn_font.c + test_stub.c linked at 0x08000000;
 see run_test.sh)
"""
import struct, sys
from unicorn import Uc, UC_ARCH_ARM, UC_MODE_THUMB, UC_MODE_MCLASS
from unicorn.arm_const import UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_SP, UC_ARM_REG_LR, UC_ARM_REG_PC

dump, fontf, pyf, binf, symf = sys.argv[1:6]
orig = open(dump, 'rb').read()
font = open(fontf, 'rb').read()
py = open(pyf, 'rb').read()
code = open(binf, 'rb').read()
sym = {l.split()[2]: int(l.split()[0], 16) for l in open(symf)}

CODE, FLASH, RAM = 0x08000000, 0x40000000, 0x20000000
FONT_BASE, PY_BASE = 0x195000, 0x012000

uc = Uc(UC_ARCH_ARM, UC_MODE_THUMB | UC_MODE_MCLASS)
uc.mem_map(CODE, 0x10000)
uc.mem_write(CODE, code)
uc.mem_map(RAM, 0x10000)
img = bytearray(b'\xff' * 0x200000)          # only the new data: no old fonts in the image
img[FONT_BASE:FONT_BASE + len(font)] = font
img[PY_BASE:PY_BASE + len(py)] = py
uc.mem_map(FLASH, 0x200000)
uc.mem_write(FLASH, bytes(img))

RET = CODE + 0xF000                          # return address: a 'b .' we stop on
uc.mem_write(RET, b'\xfe\xe7')

def call(name, *args):
    for i, a in enumerate(args):
        uc.reg_write(UC_ARM_REG_R0 + i, a)
    uc.reg_write(UC_ARM_REG_SP, RAM + 0xF000)
    uc.reg_write(UC_ARM_REG_LR, RET | 1)
    uc.emu_start(sym[name] | 1, RET, count=2000000)
    return uc.reg_read(UC_ARM_REG_R0)

OUT = RAM + 0x100
bad = 0
call('CN_FONT_Init')
assert call('CN_FONT_IsValid') & 1 and call('CN_PINYIN_IsValid') & 1, "headers not valid"

glyphs = 0
for r in range(1, 95):
    for c in range(1, 95):
        gb = ((r + 0xA0) << 8) | (c + 0xA0)
        inside = r <= 9 or 16 <= r <= 87
        okb = call('CN_FONT_GetBig', gb, OUT) & 1
        big = bytes(uc.mem_read(OUT, 32))
        oks = call('CN_FONT_GetSmall', gb, OUT + 64) & 1
        small = bytes(uc.mem_read(OUT + 64, 8))
        if bool(okb) != inside or bool(oks) != inside:
            print("FAIL availability", r, c); bad += 1; continue
        if not inside:
            continue
        glyphs += 1
        i = (r - 1) * 94 + c - 1
        if big != orig[0x180000 + i * 32:0x180000 + i * 32 + 32]: print("FAIL big", r, c); bad += 1
        if small != orig[0x1C0000 + i * 8:0x1C0000 + i * 8 + 8]: print("FAIL small", r, c); bad += 1

for gb in (0xB0A0, 0xA0A1, 0xB0FF, 0x0041):
    if call('CN_FONT_GetBig', gb, OUT) & 1: print("FAIL invalid code accepted %04X" % gb); bad += 1

P = 0x1D0000
D = P + 496 * 16
nrec = call('CN_PINYIN_RecordCount')
if nrec != 485: print("FAIL record count", nrec); bad += 1
entries = 0
KEY = RAM + 0x200
for i in range(nrec):
    ok = call('CN_PINYIN_Record', i, KEY, RAM + 0x240, RAM + 0x244) & 1
    key = bytes(uc.mem_read(KEY, 8)).split(b'\0')[0].decode()
    first = struct.unpack('<H', bytes(uc.mem_read(RAM + 0x240, 2)))[0]
    cnt = bytes(uc.mem_read(RAM + 0x244, 1))[0]
    ocode, okey, ooff, ocnt = struct.unpack_from('<I8sHH', orig, P + i * 16)
    if not ok or key != okey.rstrip(b'\0').decode().strip() or first * 2 != ooff or cnt != ocnt:
        print("FAIL record", i, key); bad += 1; continue
    call('CN_PINYIN_Entries', first, cnt, RAM + 0x400)
    got = struct.unpack('<%dH' % cnt, bytes(uc.mem_read(RAM + 0x400, cnt * 2)))
    want = [(orig[D + ooff + 2 * k] << 8) | orig[D + ooff + 2 * k + 1] for k in range(cnt)]
    if list(got) != want: print("FAIL entries", i, key); bad += 1
    entries += cnt
if call('CN_PINYIN_Record', 485, KEY, RAM + 0x240, RAM + 0x244) & 1: print("FAIL record 485 accepted"); bad += 1

# corrupt the font header: must be refused
uc.mem_write(FLASH + FONT_BASE + 20, bytes([img[FONT_BASE + 20] ^ 1]))
call('CN_FONT_Init')
if call('CN_FONT_IsValid') & 1: print("FAIL corrupt header accepted"); bad += 1
else: print("corrupt font header refused: ok")
if call('CN_PINYIN_IsValid') & 1 is False: bad += 1

print("glyphs checked: %d (big+small), pinyin records: %d, entries: %d, failures: %d" % (glyphs, nrec, entries, bad))

# ---------------------------------------------------------------------------
# Rendering test: draw mixed text with the firmware's own CN_* functions into a
# 128x64 frame buffer (8 pages x 128 columns, bit0 = top) and print it.
FB = RAM + 0x1000
uc.mem_write(FB, bytes(1024))
FLASH_FONT_OK = False

def width_big(text, ascii_adv):
    b = text.encode('gb2312'); uc.mem_write(RAM + 0x800, b + b'\0')
    return call('CN_WidthBig', RAM + 0x800, ascii_adv)

def width_small(text, ascii_adv):
    b = text.encode('gb2312'); uc.mem_write(RAM + 0x800, b + b'\0')
    return call('CN_WidthSmall', RAM + 0x800, ascii_adv)

def draw_big(text, x, line, width=8):
    """what UI_PrintStringWithFont does in a CN build (ASCII only advances here)"""
    b = text.encode('gb2312'); i = 0
    while i < len(b):
        if b[i] >= 0xA1 and i + 1 < len(b) and b[i + 1] >= 0xA1:
            if x < 128:
                call('CN_DrawBig', (b[i] << 8) | b[i + 1], FB + line * 128 + x, FB + (line + 1) * 128 + x, 128 - x)
            x += 16; i += 2
        else:
            x += width; i += 1

def draw_small(text, x, line):
    b = text.encode('gb2312'); i = 0
    while i < len(b):
        if b[i] >= 0xA1 and i + 1 < len(b) and b[i + 1] >= 0xA1:
            call('CN_DrawSmall', (b[i] << 8) | b[i + 1], FB + line * 128 + x + 1)
            x += 8; i += 2
        else:
            x += 7; i += 1

def show(lines):
    fb = bytes(uc.mem_read(FB, 1024))
    for page in lines:
        for y in range(8):
            print("".join("#" if (fb[page * 128 + x] >> y) & 1 else "." for x in range(128)).rstrip("."))
        print()

# re-initialise (the corrupt-header check above left the font invalid)
uc.mem_write(FLASH + FONT_BASE + 20, bytes([img[FONT_BASE + 20]]))
call('CN_FONT_Init')
assert call('CN_FONT_IsValid') & 1

assert width_big("设置", 8) == 32 and width_big("AB设置", 8) == 16 + 32 and width_small("设置A", 7) == 16 + 7
assert width_big("", 8) == 0
draw_big("设置频道", 0, 0)           # pages 0-1: 4 big characters
draw_small("菜单扫描信号", 0, 3)      # page 3 : small characters
draw_small("频道", 0, 4)
print("--- big, 4 characters (pages 0-1) ---"); show([0, 1])
print("--- small (pages 3-4) ---");           show([3, 4])
# Sub-menu pane as measured on the real radio (6.3.0 CN): 48 columns of list, 1 column
# of separator (x=48), then five characters from x=49. A character is 16 columns
# (2 blank + 11 ink + 3 blank), five take 5*16-1 = 79 columns, so the radio shows
# 2 blank columns on the left (x=49,50) and 2 on the right (x=126,127).
uc.mem_write(FB, bytes(1024))
X0 = 49
draw_big("按方案锁频", X0, 1)
fb = bytes(uc.mem_read(FB, 1024))
cols = [x for x in range(128) if fb[128 + x] or fb[256 + x]]
assert min(cols) == X0 + 2 and max(cols) == X0 + 4 * 16 + 12, (min(cols), max(cols))   # ink x = 51 .. 125
assert not any(fb[128 + x] or fb[256 + x] for x in range(0, X0 + 2)), "left blank columns not blank"
assert not any(fb[128 + x] or fb[256 + x] for x in (126, 127)), "right blank columns not blank"
g = bytes(uc.mem_read(RAM + 0x100, 32)); uc.mem_write(RAM + 0x100, bytes(32))
call('CN_FONT_GetBig', int.from_bytes("频".encode('gb2312'), 'big'), RAM + 0x100)
g = bytes(uc.mem_read(RAM + 0x100, 32))
for x in range(15):                    # the fifth character keeps 15 of its 16 columns
    assert fb[128 + 113 + x] == g[x] and fb[256 + 113 + x] == g[16 + x], "clip wrong at %d" % x
assert g[15] == g[31] == 0, "the cut-off column must be blank"
assert not any(fb[3 * 128:4 * 128]) and not any(fb[0:128]), "spilled into another page"
print("--- five characters from x=49 (pages 1-2): ink x=51..125, 2 blank columns each side ---"); show([1, 2])
print("render ok, text widths ok, 5-character line fits (79 columns, 2+2 blank)")

sys.exit(1 if bad else 0)
