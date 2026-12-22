#!/usr/bin/env python3
"""Build the 14x14 Chinese font image (firmware option ENABLE_FEAT_F4HWN_CN14, header "CNF2").

Inputs : --k1    an external-flash dump of a factory UV-K1 (hanzi bitmaps: GB2312 level 1 and 2,
                 32 B / glyph, 16x16 page layout, starting at flash 0x110000 + 154 glyphs);
         --base  cnfont.bin made by gen_cnfont.py (symbols and the small font are taken from it).
Output : cnfont14.bin (flash 0x18C000, 224 KiB) and cnfont14.uf2; cnpinyin.bin is unchanged
         (use the one of gen_cnfont.py). Layout: see App/cn_font.h.
The factory dump is not part of this repository; keep it yourself.
Every glyph is re-read from the output and compared with the source before anything is written.
"""
import argparse, os, struct, sys, zlib
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gen_cnfont as g

FONT_BASE = 0x18C000
SYM_BASE  = 0x18D000
HAN_BASE  = 0x194000
HAN_SIZE  = 0x027000
FONT_END  = 0x1CA000
GLYPH     = 23                       # 13 columns (2..14) x 14 rows (1..14) = 182 bits
COL0, NCOL, ROW0, NROW = 2, 13, 1, 14
K1_HAN, K1_L1, K1_L2 = 0x110000, 154, 3914   # glyph slot of GB2312 B0A1 and D8A1, 94 columns per row
K1_SYM = 0x106300                            # GB2312 A1A1 (rows 1..9, 94 columns per row, 32 B/glyph)


def pack14(gl):
    acc = 0
    for i in range(NCOL):
        v = 0
        for y in range(NROW):
            v |= ((gl[((y + ROW0) // 8) * 16 + COL0 + i] >> ((y + ROW0) % 8)) & 1) << y
        acc |= v << (NROW * i)
    for x in range(16):
        for y in range(16):
            if (gl[(y // 8) * 16 + x] >> (y % 8)) & 1 and not (COL0 <= x < COL0 + NCOL and ROW0 <= y < ROW0 + NROW):
                raise ValueError("pixel outside the 13x14 window")
    return acc.to_bytes(GLYPH, 'little')


def unpack14(b):
    acc = int.from_bytes(b, 'little')
    gl = bytearray(32)
    for i in range(NCOL):
        v = (acc >> (NROW * i)) & ((1 << NROW) - 1)
        for y in range(NROW):
            if (v >> y) & 1:
                gl[((y + ROW0) // 8) * 16 + COL0 + i] |= 1 << ((y + ROW0) % 8)
    return bytes(gl)


def k1_glyph(k1, r, c):
    """GB2312 row r (16..87), column c (1..94) -> 32 bytes. Level 1 ends in row 55 at column 89."""
    base = K1_L1 if r < 56 else K1_L2 - 40 * 94
    slot = base + (r - 16) * 94 + (c - 1)
    a = K1_HAN + slot * 32
    return k1[a:a + 32]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--k1", required=True)
    ap.add_argument("--base", required=True)
    ap.add_argument("-o", "--out", default="out14")
    a = ap.parse_args()
    k1 = open(a.k1, 'rb').read()
    base = open(a.base, 'rb').read()
    assert len(k1) == 0x200000 and len(base) == g.FONT_END - g.FONT_BASE and base[:4] == b'CNF1'

    # symbols: the factory glyph wherever it has one, else the 12x12 font's glyph
    old_sym = base[g.SYM_BASE - g.FONT_BASE:][:846 * 32]
    sym = bytearray()
    from_k1 = 0
    for i in range(846):
        gl = k1[K1_SYM + i * 32:K1_SYM + i * 32 + 32]
        if any(gl):
            sym += gl; from_k1 += 1
        else:
            sym += old_sym[i * 32:i * 32 + 32]
    sym = bytes(sym)
    print("symbols: %d from the factory font, %d from the 12x12 font (%d empty in both)" % (
        from_k1, sum(1 for i in range(846) if not any(k1[K1_SYM + i * 32:K1_SYM + i * 32 + 32]) and any(old_sym[i * 32:i * 32 + 32])),
        sum(1 for i in range(846) if not any(k1[K1_SYM + i * 32:K1_SYM + i * 32 + 32]) and not any(old_sym[i * 32:i * 32 + 32]))))
    small = base[g.SMALL_BASE - g.FONT_BASE:][:7614 * 8]
    han = bytearray()
    blank = 0
    for r in range(16, 88):
        for c in range(1, 95):
            gl = k1_glyph(k1, r, c)
            if not any(gl):
                blank += 1
            han += pack14(gl)
    assert len(han) == 6768 * GLYPH and len(han) <= HAN_SIZE
    # the old header carries the pinyin length and CRCs
    old = base[:64]
    py_len, py_crc = struct.unpack_from('<I', old, 36)[0], struct.unpack_from('<I', old, 52)[0]
    hdr = struct.pack('<4sHH' + 'I' * 13, b'CNF2', 1, 64, SYM_BASE, len(sym), HAN_BASE, len(han),
                      g.SMALL_BASE, len(small), g.PINYIN_BASE, py_len,
                      g.crc32(sym), g.crc32(bytes(han)), g.crc32(small), py_crc, 0)
    hdr += struct.pack('<I', g.crc32(hdr))
    assert len(hdr) == 64
    img = bytearray(b'\xff' * (FONT_END - FONT_BASE))
    for addr, blob in ((FONT_BASE, hdr.ljust(0x1000, b'\xff')), (SYM_BASE, sym),
                       (HAN_BASE, bytes(han)), (g.SMALL_BASE, small)):
        img[addr - FONT_BASE:addr - FONT_BASE + len(blob)] = blob
    assert SYM_BASE + len(sym) <= HAN_BASE and HAN_BASE + len(han) <= HAN_BASE + HAN_SIZE
    assert HAN_BASE + HAN_SIZE == g.SMALL_BASE
    # verify
    n = 0
    for r in range(16, 88):
        for c in range(1, 95):
            off = HAN_BASE - FONT_BASE + ((r - 16) * 94 + c - 1) * GLYPH
            assert unpack14(bytes(img[off:off + GLYPH])) == k1_glyph(k1, r, c), (r, c)
            n += 1
    print("verified lossless: %d hanzi slots (%d blank), 13x14 window, %d B/glyph" % (n, blank, GLYPH))
    os.makedirs(a.out, exist_ok=True)
    open(os.path.join(a.out, "cnfont14.bin"), 'wb').write(img)
    open(os.path.join(a.out, "cnfont14.uf2"), 'wb').write(g.uf2([(FONT_BASE, bytes(img))]))
    print("cnfont14.bin %d B" % len(img))


if __name__ == "__main__":
    sys.exit(main())
