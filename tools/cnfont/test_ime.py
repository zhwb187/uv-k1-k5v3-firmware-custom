#!/usr/bin/env python3
"""Run ime_cn.c / ime_cn_ui.c / cn_font.c (cross-compiled for Cortex-M0+) in Unicorn and check the
input method: EN multi-tap, T9 pinyin, character choice, paging, the two layouts, the 10 byte
name buffer (two-byte characters, pairs, delete), the candidate panel and the 19 x 9 badge.

  python test_ime.py CNFONT.BIN CNPINYIN.BIN T.BIN T.SYM
"""
import struct, sys
from unicorn import Uc, UC_ARCH_ARM, UC_MODE_THUMB, UC_MODE_MCLASS
from unicorn.arm_const import UC_ARM_REG_R0, UC_ARM_REG_SP, UC_ARM_REG_LR

fontf, pyf, binf, symf = sys.argv[1:5]
font = open(fontf, 'rb').read(); py = open(pyf, 'rb').read(); code = open(binf, 'rb').read()
sym = {l.split()[2]: int(l.split()[0], 16) for l in open(symf)}

CODE, FLASH, RAM = 0x08000000, 0x40000000, 0x20000000
uc = Uc(UC_ARCH_ARM, UC_MODE_THUMB | UC_MODE_MCLASS)
uc.mem_map(CODE, 0x10000); uc.mem_write(CODE, code)
uc.mem_map(RAM, 0x20000)
img = bytearray(b'\xff' * 0x200000)
img[0x195000:0x195000 + len(font)] = font; img[0x012000:0x012000 + len(py)] = py
uc.mem_map(FLASH, 0x200000); uc.mem_write(FLASH, bytes(img))
RET = CODE + 0xF000; uc.mem_write(RET, b'\xfe\xe7')

# ---- Python view of the pinyin table (the reference) ----
magic, ver, nrec, nent, hs, crc = struct.unpack_from('<4sHHHHI', py, 0)
recs = []
for i in range(nrec):
    k5, off, cnt, _ = struct.unpack_from('<IHBB', py, 16 + i * 8)
    key = ""
    while k5 & 31:
        key += chr((k5 & 31) + 96); k5 >>= 5
    recs.append((key, off, cnt))
dbase = 16 + nrec * 8
entries = [(py[dbase + 2 * i] << 8) | py[dbase + 2 * i + 1] for i in range(nent)]
T9 = {c: d for d, s in {'2': 'abc', '3': 'def', '4': 'ghi', '5': 'jkl', '6': 'mno', '7': 'pqrs', '8': 'tuv', '9': 'wxyz'}.items() for c in s}
def matches(digits):
    return [r for r in recs if len(r[0]) == len(digits) and all(T9[c] == d for c, d in zip(r[0], digits))]
def hanzi(rec):
    return entries[rec[1]:rec[1] + rec[2]]


def call(name, *args):
    sp = RAM + 0x1F000
    extra = args[4:]
    if extra:
        sp -= 8 * ((len(extra) + 1) // 2)
        for i, a in enumerate(extra):
            uc.mem_write(sp + 4 * i, struct.pack('<I', a))
    for i, a in enumerate(args[:4]):
        uc.reg_write(UC_ARM_REG_R0 + i, a)
    uc.reg_write(UC_ARM_REG_SP, sp); uc.reg_write(UC_ARM_REG_LR, RET | 1)
    uc.emu_start(sym[name] | 1, RET, count=3000000)
    return uc.reg_read(UC_ARM_REG_R0)


BUF, CUR, KEY, GB = RAM + 0x100, RAM + 0x140, RAM + 0x160, RAM + 0x180
USED, CHANGED, REDRAW = 1, 2, 4
failures = 0
checks = 0


def check(cond, msg):
    global failures, checks
    checks += 1
    if not cond:
        failures += 1
        print("FAIL:", msg)


def setbuf(data, cursor, cap=10):
    b = bytes(data).ljust(cap, b' ')[:cap]
    uc.mem_write(BUF, b); uc.mem_write(CUR, bytes([cursor]))


def text(cap=10): return bytes(uc.mem_read(BUF, cap))
def cur(): return bytes(uc.mem_read(CUR, 1))[0]
def key(k, held=0, cap=10): return call('IME_Key', k, held, BUF, cap, CUR)
def mode(): return call('IME_Mode')
def candidates():
    out = []
    n = call('IME_CandCount')
    for i in range(n):
        call('IME_PinyinKey', i, KEY)
        out.append(bytes(uc.mem_read(KEY, 8)).split(b'\0')[0].decode())
    return out
def page():
    n = call('IME_HanziPage', GB)
    return list(struct.unpack('<%dH' % n, bytes(uc.mem_read(GB, 2 * n))))
def gbs(g): return bytes([g >> 8, g & 255])


call('CN_FONT_Init')
assert call('CN_FONT_IsValid') & 1 and call('CN_PINYIN_IsValid') & 1

# ---------------- EN multi-tap: digit, UPPER, lower ----------------
call('IME_Begin', 0); setbuf(b'', 0)
seq = []
for _ in range(8):
    key(2); seq.append(chr(text()[0]))
check(seq == list("2ABCabc2"), "key 2 cycle %r" % seq)
key(3); check(text()[0:1] == b'3', "another key restarts with the digit")
call('IME_Begin', 0); setbuf(b'', 0)
seq = []
for _ in range(3):
    key(0); seq.append(chr(text()[0]))
check(seq == ['0', ' ', '0'], "key 0 cycle %r" % seq)
check(key(5, held=1) == USED | CHANGED and text()[0:1] == b'5', "held digit")
check(cur() == 0, "multi-tap does not move the cursor")

# ---------------- EN: UP / DOWN change the character ----------------
setbuf(b'a', 0)
key(11); check(text()[0:1] == b'b', "UP: a -> b")
setbuf(b'a', 0)
key(12); check(text()[0:1] == b']', "DOWN from 'a' skips ` _ ^ -> ] got %r" % text()[0:1])

# ---------------- mode switch ----------------
call('IME_Begin', 0)
check(mode() == 0, "starts in EN")
check(key(15) == USED | REDRAW and mode() == 1, "F -> PY")
check(key(15) == USED | REDRAW and mode() == 0, "F -> EN")
check(key(15, held=1) == USED | CHANGED, "held F types '#'")

# ---------------- PY: T9, candidates ----------------
call('IME_Begin', 0); setbuf(b'', 0); key(15)
for d in (4, 2, 6):
    check(key(d) & USED, "digit %d used in PY" % d)
want = [r[0] for r in matches("426")]
check(candidates() == want and want[:4] == ['han', 'gan', 'gao', 'hao'], "candidates %r want %r" % (candidates(), want))
check(page() == hanzi(matches("426")[0])[:9], "first page of 'han'")

# panel (full layout)
# gFrameBuffer is a .bss variable of the test image: find it in the symbol table
fb_addr = sym.get('gFrameBuffer')
check(fb_addr is not None, "gFrameBuffer symbol")
uc.mem_write(fb_addr, bytes(7 * 128))
log_addr = sym['gLog']; uc.mem_write(log_addr, bytes(1024)); uc.mem_write(sym['gLogLen'], bytes(4))
call('IME_DrawPanel', 2)
log = bytes(uc.mem_read(log_addr, 1024)).split(b'\0')[0].decode('latin1')
# 18 characters of 7 columns fit the line; the 4th pinyin (" >han  gan  gao  hao" = 20) does not,
# so the line ends with " ~" (room for it is kept: 16 characters for the pinyin)
check("S: >han  gan  gao ~@0,2;" in log, "pinyin line: %r" % log[:60])
for k in range(9):
    x = (k % 5) * 24; pg = 3 if k < 5 else 5
    check("B:%d@%d,%d;" % (k + 1, x, pg) in log, "digit %d at x=%d page %d" % (k + 1, x, pg))
fb = bytes(uc.mem_read(fb_addr, 7 * 128))
big = {}
for k in range(9):
    pg = 3 if k < 5 else 5; x = (k % 5) * 24 + 8
    call('CN_FONT_GetBig', page()[k], GB + 64)
    g = bytes(uc.mem_read(GB + 64, 32))
    check(fb[pg * 128 + x:pg * 128 + x + 16] == g[:16] and fb[(pg + 1) * 128 + x:(pg + 1) * 128 + x + 16] == g[16:],
          "character %d drawn" % (k + 1))

# panel in EN mode draws nothing
call('IME_Begin', 0); uc.mem_write(fb_addr, bytes(7 * 128)); uc.mem_write(log_addr, bytes(1024)); uc.mem_write(sym['gLogLen'], bytes(4))
call('IME_DrawPanel', 2)
check(bytes(uc.mem_read(log_addr, 8)) == bytes(8) and not any(uc.mem_read(fb_addr, 7 * 128)), "no panel in EN mode")

# ---------------- choosing a character ----------------
call('IME_Begin', 0); setbuf(b'', 0); key(15)
for d in (4, 2, 6): key(d)
check(key(10) == USED | REDRAW and call('IME_InPick') & 1, "MENU (short) starts choosing")
check(key(10) == USED | REDRAW, "MENU again while choosing is ignored")
ev = key(1)
check(ev == USED | CHANGED | REDRAW, "pick key 1 -> ev %d" % ev)
expect = hanzi(matches("426")[0])[0]
check(text()[0:2] == gbs(expect) and cur() == 2, "inserted %04X cursor %d text %r" % (expect, cur(), text()))
check(not (call('IME_InPick') & 1) and call('IME_CandCount') == 0, "typed pinyin cleared after the choice")

# paging
call('IME_Begin', 0); setbuf(b'', 0); key(15)
for d in (4, 2, 6): key(d)
key(10)
han = hanzi(matches("426")[0])
key(12); check(page() == han[9:18], "DOWN: second page")
key(12); key(12); check(page() == han[27:30], "DOWN x3: last page has %d" % len(han[27:30]))
key(12); check(page() == han[0:9], "DOWN wraps to the first page")
key(11); check(page() == han[27:30], "UP from the first page wraps to the last")
check(key(1) & USED and text()[0:2] == gbs(han[27]), "key 1 on the last page picks entry 27")

# EXIT leaves the choice, then drops the typed pinyin
call('IME_Begin', 0); setbuf(b'', 0); key(15)
for d in (4, 2, 6): key(d)
key(10)
check(key(13) == USED | REDRAW and not (call('IME_InPick') & 1) and call('IME_CandCount') == 4, "EXIT leaves the choice")
check(key(13) == USED | REDRAW and call('IME_CandCount') == 0, "EXIT drops the typed pinyin")
check(key(13) == 0, "EXIT at the start with nothing typed is left to the caller")

# UP / DOWN along the pinyin list
call('IME_Begin', 0); setbuf(b'', 0); key(15)
for d in (4, 2, 6): key(d)
key(12); check(candidates()[0] == 'gan' and page() == hanzi(matches("426")[1])[:9], "DOWN selects the next pinyin")
key(11); check(candidates()[0] == 'han', "UP selects the previous pinyin")

# STAR: drop the last key, then delete characters
call('IME_Begin', 0); setbuf(b'', 0); key(15)
key(4); key(2)
key(14); check(call('IME_CandCount') == len(matches("4")) and len(matches("4")) > 0, "* drops the last typed key")
key(14); check(call('IME_CandCount') == 0, "* drops the first typed key")

# ---------------- boundaries of the 10 byte name ----------------
han0 = gbs(han[0])
call('IME_Begin', 0); setbuf(b'', 9); key(15)
for d in (4, 2, 6): key(d)
key(10)
check(key(1) == 0 and text() == b' ' * 10 and cur() == 9, "one byte left: no character")
call('IME_Begin', 0); setbuf(b'', 8); key(15)
for d in (4, 2, 6): key(d)
key(10)
check(key(1) & USED and text()[8:10] == han0 and cur() == 9, "two bytes left: character fits, cursor stays on the last byte")

# overwriting half of a character blanks the other half
call('IME_Begin', 0); setbuf(han0 + b'ab', 1)
key(2); check(text()[0:4] == b' 2ab', "overwrite 2nd half -> %r" % text()[:4])
call('IME_Begin', 0); setbuf(han0 + b'ab', 0)
key(2); check(text()[0:4] == b'2 ab', "overwrite 1st half -> %r" % text()[:4])
call('IME_Begin', 0); setbuf(b'A' + han0 + b'B', 1); key(15)
for d in (4, 2, 6): key(d)
key(10); key(2)      # choose the second character over the existing one
check(text()[1:3] == gbs(hanzi(matches("426")[0])[1]) and text()[0:1] == b'A' and text()[3:4] == b'B', "replace a character by a character %r" % text())

# delete
call('IME_Begin', 0); setbuf(b'A' + han0 + b'B', 4)
key(14); check(text() == b'A' + han0 + b' ' * 7 and cur() == 3, "* before 'B': %r cur %d" % (text(), cur()))
key(14); check(text() == b'A' + b' ' * 9 and cur() == 1, "* deletes the character before the cursor (two bytes)")
key(14); check(text() == b' ' * 10 and cur() == 0, "* again")
setbuf(b'XY', 0); key(14); check(text()[0:2] == b'Y ' and cur() == 0, "* at the start deletes forward")

# cursor movement is pair aware
call('IME_Begin', 0); setbuf(han0 + b'Z', 0)
check(key(10) == USED | CHANGED and cur() == 2, "MENU skips a whole character")
check(key(13) == USED | CHANGED and cur() == 0, "EXIT steps back over a whole character")
check(key(13) == 0, "EXIT at 0 not used")
setbuf(b'ABCDEFGHIJ', 9); check(key(10) == 0, "MENU on the last byte is left to the caller")

# ---------------- compact layout ----------------
call('IME_Begin', 1); setbuf(b'', 0); key(15)
for d in (4, 2, 6): key(d)
check(call('IME_PageSize') == 4 and call('IME_PanelPages') == 3, "compact: 4 per page, 3 pages")
check(page() == hanzi(matches("426")[0])[:4], "compact page")
uc.mem_write(fb_addr, bytes(7 * 128)); uc.mem_write(log_addr, bytes(1024)); uc.mem_write(sym['gLogLen'], bytes(4))
call('IME_DrawPanel', 2)
log = bytes(uc.mem_read(log_addr, 1024)).split(b'\0')[0].decode('latin1')
check("B:4@72,3;" in log and "B:5@" not in log and "@0,5;" not in log, "compact draws one row of 4: %r" % log)
key(10)
check(key(5) == 0 and text()[0:1] == b' ', "compact: key 5 does nothing")
key(12); check(page() == hanzi(matches("426")[0])[4:8], "compact: next page")
check(key(4) & USED and text()[0:2] == gbs(hanzi(matches("426")[0])[7]), "compact: key 4 picks the 4th")
check(call('IME_PanelPages') == 3, "pages")
call('IME_Begin', 0); check(call('IME_PanelPages') == 5, "full: 5 pages")

# a panel that does not fit is not drawn
call('IME_Begin', 0); key(15)
for d in (4, 2, 6): key(d)
uc.mem_write(log_addr, bytes(1024)); uc.mem_write(sym['gLogLen'], bytes(4))
call('IME_DrawPanel', 3)
check(bytes(uc.mem_read(log_addr, 4)) == bytes(4), "full panel from page 3 does not fit")

# ---------------- choosing a character: the first pinyin is shown inverted ----------------
call('IME_Begin', 0); key(15)
for d in (4, 2, 6): key(d)
uc.mem_write(fb_addr, bytes(7 * 128)); uc.mem_write(log_addr, bytes(1024)); uc.mem_write(sym['gLogLen'], bytes(4))
call('IME_DrawPanel', 2)
check(not any(bytes(uc.mem_read(fb_addr, 7 * 128))[2 * 128:3 * 128]), "typing pinyin: nothing inverted")
key(10)
check(call('IME_InPick') & 1, "MENU enters the character choice")
uc.mem_write(fb_addr, bytes(7 * 128)); uc.mem_write(log_addr, bytes(1024)); uc.mem_write(sym['gLogLen'], bytes(4))
call('IME_DrawPanel', 2)
row = bytes(uc.mem_read(fb_addr, 7 * 128))[2 * 128:3 * 128]
n1 = len(candidates()[0])
want = bytes([0xFF if 14 <= x < 14 + 7 * n1 else 0 for x in range(128)])
check(row == want, "choosing: the first pinyin (%d letters) is inverted at columns 14..%d" % (n1, 14 + 7 * n1 - 1))
check(not any(bytes(uc.mem_read(fb_addr, 7 * 128))[0:2 * 128]), "nothing above the panel is touched")

# ---------------- other inputs ----------------
check(call('IME_Key', 2, 0, BUF, 1, CUR) == 0, "capacity 1 refused")
check(call('IME_Key', 2, 0, BUF, 65, CUR) == 0, "capacity 65 refused")
call('IME_Begin', 0); setbuf(b'', 0, cap=32)
setbuf(b'', 20, cap=32); key(2, cap=32); check(text(32)[20:21] == b'2', "capacity 32")
call('IME_Begin', 0); setbuf(b'', 60, cap=64); key(2, cap=64); check(text(64)[60:61] == b'2', "capacity 64")
# PY: the 6 key limit, a space with 0
call('IME_Begin', 0); setbuf(b'ab', 1); key(15)
ev = key(0)
check((ev & (USED | CHANGED)) == (USED | CHANGED) and text()[1:2] == b' ' and cur() == 2, "0 types a space and advances")
for d in (2, 2, 2, 2, 2, 2): key(d)
check(key(2) == 0, "at most 6 pinyin keys")


# ---------------- the " ~" mark ----------------
def pinyin_line(digits, layout=0):
    call('IME_Begin', layout); setbuf(b'', 0); key(15)
    for d in digits: key(d)
    uc.mem_write(log_addr, bytes(1024)); uc.mem_write(sym['gLogLen'], bytes(4))
    call('IME_DrawPanel', 2)
    lg = bytes(uc.mem_read(log_addr, 1024)).split(b'\0')[0].decode('latin1')
    start = lg.index("S:") + 2
    return lg[start:lg.index("@", start)]
check(pinyin_line([2]) == " >a  b  c", "all fit, no mark: %r" % pinyin_line([2]))
check(pinyin_line([4, 2, 6]) == " >han  gan  gao ~", "426: %r" % pinyin_line([4, 2, 6]))
check(pinyin_line([7, 2, 6]) == " >san  pan  pao ~", "726: %r" % pinyin_line([7, 2, 6]))
check(pinyin_line([7, 4, 2, 6]) == " >shan  shao ~", "7426: %r" % pinyin_line([7, 4, 2, 6]))
# every combination of the table: never wider than 18 characters, the mark exactly when something is cut
total = 0
for code in sorted({"".join(T9[c] for c in r[0]) for r in recs}, key=lambda c: (len(c), c)):
    cands = matches(code)
    ln = pinyin_line([int(d) for d in code])
    total += 1
    if len(ln) > 18:
        check(False, "line too wide for %s: %r" % (code, ln))
    full = " >" + "  ".join(r[0] for r in cands)
    if len(full) <= 18:
        check(ln == full, "%s should fit: %r" % (code, ln))
    else:
        check(ln.endswith(" ~") and ln.startswith(" >") and len(ln) <= 18, "%s should be cut with ~: %r" % (code, ln))
print("pinyin lines checked for %d key combinations" % total)

# ---------------- the badge: 19 x 9, corners blank ----------------
uc.mem_write(fb_addr, bytes(7 * 128))
call('IME_Begin', 0); key(15)
call('IME_DrawBadge', 109, 47)
fb = bytes(uc.mem_read(fb_addr, 7 * 128))
pix = lambda x, y: (fb[(y >> 3) * 128 + x] >> (y & 7)) & 1
bad = []
for y in range(56):
    for x in range(128):
        inside = 109 <= x <= 127 and 47 <= y <= 55
        corner = x in (109, 127) and y in (47, 55)
        want = 1 if (inside and not corner) else 0
        if pix(x, y) != want:
            bad.append((x, y))
check(not bad, "badge pixels differ at %r" % bad[:6])
uc.mem_write(fb_addr, bytes(7 * 128)); call('IME_DrawBadge', 100, 10)
fb = bytes(uc.mem_read(fb_addr, 7 * 128))
check(sum(bin(b).count('1') for b in fb) == 19 * 9 - 4, "badge at y=10 has %d pixels" % sum(bin(b).count('1') for b in fb))
uc.mem_write(fb_addr, bytes(7 * 128)); call('IME_DrawBadge', 110, 50)
check(not any(uc.mem_read(fb_addr, 7 * 128)), "badge that does not fit is not drawn")

print("checks: %d, failures: %d" % (checks, failures))
sys.exit(1 if failures else 0)
