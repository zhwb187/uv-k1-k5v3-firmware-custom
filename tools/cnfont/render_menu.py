#!/usr/bin/env python3
"""Render the sub-menu screen from the real firmware data:
 * cn_font.c (cross-compiled, runs in Unicorn) draws the characters,
 * the menu name table and the category names come from the built asset pack.

  python render_menu.py DUMP CNFONT.BIN CNPINYIN.BIN T.BIN T.SYM CN.ASSETS.BIN CN.SYM
"""
import sys
from unicorn import Uc, UC_ARCH_ARM, UC_MODE_THUMB, UC_MODE_MCLASS
from unicorn.arm_const import UC_ARM_REG_R0, UC_ARM_REG_SP, UC_ARM_REG_LR

sys.stdout.reconfigure(encoding='utf-8')
dump, fontf, pyf, binf, symf, assetf, nmf = sys.argv[1:8]
font = open(fontf, 'rb').read(); py = open(pyf, 'rb').read(); code = open(binf, 'rb').read()
assets = open(assetf, 'rb').read()
sym = {l.split()[2]: int(l.split()[0], 16) for l in open(symf)}
nm = {l.split()[3]: (int(l.split()[0], 16), int(l.split()[1], 16)) for l in open(nmf)}

CODE, FLASH, RAM = 0x08000000, 0x40000000, 0x20000000
uc = Uc(UC_ARCH_ARM, UC_MODE_THUMB | UC_MODE_MCLASS)
uc.mem_map(CODE, 0x10000); uc.mem_write(CODE, code)
uc.mem_map(RAM, 0x10000)
img = bytearray(b'\xff' * 0x200000)
img[0x195000:0x195000 + len(font)] = font; img[0x012000:0x012000 + len(py)] = py
uc.mem_map(FLASH, 0x200000); uc.mem_write(FLASH, bytes(img))
RET = CODE + 0xF000; uc.mem_write(RET, b'\xfe\xe7')
FB = RAM + 0x1000


def call(name, *args):
    for i, a in enumerate(args):
        uc.reg_write(UC_ARM_REG_R0 + i, a)
    uc.reg_write(UC_ARM_REG_SP, RAM + 0xF000); uc.reg_write(UC_ARM_REG_LR, RET | 1)
    uc.emu_start(sym[name] | 1, RET, count=2000000)
    return uc.reg_read(UC_ARM_REG_R0)


call('CN_FONT_Init')
assert call('CN_FONT_IsValid') & 1


def table(name, row):
    addr, size = nm[name]
    off = 32 + addr - 0x90000000                       # 32-byte pack header, payload linked at 0x90000000
    n = size // row
    return [assets[off + i * row: off + (i + 1) * row].split(b'\0')[0] for i in range(n)]


names = table('MenuListName', 7)
cats = table('CategoryNames', 9)


def big(b, x, page, ascii_adv=8):
    i = 0
    while i < len(b):
        if b[i] >= 0xA1 and i + 1 < len(b):
            if x < 128:
                call('CN_DrawBig', (b[i] << 8) | b[i + 1], FB + page * 128 + x, FB + (page + 1) * 128 + x, 128 - x)
            x += 16; i += 2
        else:
            x += ascii_adv; i += 1


def small(b, x, page):
    i = 0
    while i < len(b):
        if b[i] >= 0xA1 and i + 1 < len(b):
            call('CN_DrawSmall', (b[i] << 8) | b[i + 1], FB + page * 128 + x + 1); x += 8; i += 2
        else:
            x += 7; i += 1


def width(b, h, a):
    return sum(h if v >= 0xA1 else a for v in b) - (len([v for v in b if v >= 0xA1]) // 2) * h  # placeholder, not used


def screen(cursor, right_lines):
    uc.mem_write(FB, bytes(1024))
    fb = bytearray(1024)
    prev, cur, nxt = names[cursor - 1], names[cursor], names[(cursor + 1) % len(names)]
    small(prev, 0, 1); big(cur, 0, 2); small(nxt, 0, 4)
    for y in range(0, 56):                                 # separator at x = 48
        pass
    for k, line in enumerate(right_lines):                 # sub-menu pane, big font from x = 49
        big(line, 49, 1 + 2 * k)
    fb = bytearray(uc.mem_read(FB, 1024))
    for p in range(7):                                      # draw the separator in the copy
        fb[p * 128 + 48] = 0xFF
    for p in range(8 * 0, 7):
        pass
    # invert the selected row of the list like the firmware does (pages 2,3 x < 48)
    for x in range(48):
        fb[2 * 128 + x] ^= 0xFF; fb[3 * 128 + x] ^= 0xFF
    for page in range(7):
        for y in range(8):
            print("".join("#" if (fb[page * 128 + x] >> y) & 1 else "." for x in range(128)))
    print()


gb = lambda s: s.encode('gb2312')
print("menu names:", len(names), " categories:", [c.decode('gb2312') for c in cats])
idx = [i for i, n in enumerate(names) if n == gb("发射锁")][0]
print("=== selected: 发射锁, right pane: two big lines of 5 characters (as on the radio) ===")
screen(idx, [gb("按方案锁频"), gb("详见菜单")])
print("longest 3-character name:", max(names, key=lambda n: len(n)).decode('gb2312'),
      " all names fit 6 bytes:", all(len(n) <= 6 for n in names))
