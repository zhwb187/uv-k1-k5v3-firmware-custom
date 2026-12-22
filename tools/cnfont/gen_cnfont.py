#!/usr/bin/env python3
"""Build the Chinese font / pinyin data for the new external-flash layout.

Input : an external-flash dump of the 6.3.0 CN release (02-external-flash.bin).
Output: cnfont.bin    (flash 0x195000, 212 KiB)  big font + small font + header
        cnpinyin.bin  (flash 0x012000,  24 KiB)  pinyin table
        *.uf2         same data as UF2 (ichi flashing flow)

Layout and formats: see 汉化-外部Flash布局规划.md.
Everything is lossless; the script re-reads its own output and compares it with
the source glyph by glyph before it writes anything.
"""
import argparse, os, struct, sys, zlib

# ---- layout (flash addresses) ----
PINYIN_BASE = 0x012000
PINYIN_SIZE = 0x006000            # 24 KiB
FONT_BASE   = 0x195000
HDR_SIZE    = 0x001000
SYM_BASE    = 0x196000
SYM_SIZE    = 0x007000            # 28 KiB
HAN_BASE    = 0x19D000
HAN_SIZE    = 0x01E000            # 120 KiB
SMALL_BASE  = 0x1BB000
SMALL_SIZE  = 0x00F000            # 60 KiB
FONT_END    = 0x1CA000            # first byte of the firmware asset zone

# ---- source (6.3.0 CN dump) ----
SRC_BIG, SRC_SMALL, SRC_PY = 0x180000, 0x1C0000, 0x1D0000
SRC_PY_RECS, SRC_PY_PAD = 485, 176

COLS = 94
SYM_ROWS = range(1, 10)           # GB2312 rows 1..9
HAN_ROWS = range(16, 88)          # rows 16..87
HAN_GLYPH = 18                    # 12x12 packed
T9 = {c: d for d, s in {'2': 'abc', '3': 'def', '4': 'ghi', '5': 'jkl',
                        '6': 'mno', '7': 'pqrs', '8': 'tuv', '9': 'wxyz'}.items() for c in s}


def crc32(b):
    return zlib.crc32(b) & 0xFFFFFFFF


# ---------------- glyph packing ----------------
def pack12(g):
    """32-byte 16x16 page glyph -> 18 bytes (12 columns x 12 rows, cols/rows 2..13)."""
    acc = 0
    for i, x in enumerate(range(2, 14)):
        v = 0
        for y in range(2, 14):
            v |= ((g[(y // 8) * 16 + x] >> (y % 8)) & 1) << (y - 2)
        acc |= v << (12 * i)
    # nothing may lie outside the 12x12 window
    for x in range(16):
        for y in range(16):
            if (g[(y // 8) * 16 + x] >> (y % 8)) & 1 and not (2 <= x < 14 and 2 <= y < 14):
                raise ValueError("pixel outside 12x12 window")
    return acc.to_bytes(HAN_GLYPH, 'little')


def unpack12(b):
    acc = int.from_bytes(b, 'little')
    g = bytearray(32)
    for i, x in enumerate(range(2, 14)):
        v = (acc >> (12 * i)) & 0xFFF
        for y in range(2, 14):
            if (v >> (y - 2)) & 1:
                g[(y // 8) * 16 + x] |= 1 << (y % 8)
    return bytes(g)


def small_index(r, c):
    k = r - 1 if r <= 9 else r - 7
    return k * COLS + (c - 1)


# ---------------- builders ----------------
def build_fonts(src):
    sym = bytearray()
    for r in SYM_ROWS:
        for c in range(1, COLS + 1):
            a = SRC_BIG + ((r - 1) * COLS + (c - 1)) * 32
            sym += src[a:a + 32]
    han = bytearray()
    for r in HAN_ROWS:
        for c in range(1, COLS + 1):
            a = SRC_BIG + ((r - 1) * COLS + (c - 1)) * 32
            han += pack12(src[a:a + 32])
    small = bytearray()
    for r in list(SYM_ROWS) + list(HAN_ROWS):
        for c in range(1, COLS + 1):
            a = SRC_SMALL + ((r - 1) * COLS + (c - 1)) * 8
            small += src[a:a + 8]
    assert len(sym) == 846 * 32 and len(han) == 6768 * HAN_GLYPH and len(small) == 7614 * 8
    return bytes(sym), bytes(han), bytes(small)


def key5(s):
    v = 0
    for i, ch in enumerate(s):
        v |= (ord(ch) - 96) << (5 * i)
    return v


def unkey5(v):
    s = ""
    while v & 31:
        s += chr((v & 31) + 96)
        v >>= 5
    return s


def t9code(s):
    return int(''.join(T9[c] for c in s))


def build_pinyin(src):
    recs = [struct.unpack_from('<I8sHH', src, SRC_PY + i * 16) for i in range(SRC_PY_RECS)]
    data_base = SRC_PY + (SRC_PY_RECS + SRC_PY_PAD // 16) * 16
    assert all(x == 0 for x in src[SRC_PY + SRC_PY_RECS * 16:data_base])
    out_recs = bytearray()
    exp = 0
    for code, key, off, cnt in recs:
        s = key.rstrip(b'\0').decode().strip()
        assert 1 <= len(s) <= 6 and s.isalpha() and s.islower()
        assert t9code(s) == code, s                     # T9 code is derivable
        assert off == exp * 2 and cnt < 256             # offsets are cumulative
        out_recs += struct.pack('<IHBB', key5(s), exp, cnt, 0)
        exp += cnt
    nent = exp
    data = src[data_base:data_base + nent * 2]
    payload = bytes(out_recs) + data
    hdr = struct.pack('<4sHHHHI', b'CNP1', 1, len(recs), nent, 16, crc32(payload))
    blob = hdr + payload
    assert len(blob) <= PINYIN_SIZE, len(blob)
    return blob.ljust(PINYIN_SIZE, b'\xff'), len(blob)


def build_header(sym, han, small, pinyin_payload_len, pinyin_crc):
    h = struct.pack('<4sHH' + 'I' * 13, b'CNF1', 1, 64,
                    SYM_BASE, len(sym), HAN_BASE, len(han), SMALL_BASE, len(small),
                    PINYIN_BASE, pinyin_payload_len,
                    crc32(sym), crc32(han), crc32(small), pinyin_crc, 0)
    h += struct.pack('<I', crc32(h))
    assert len(h) == 64
    return h.ljust(HDR_SIZE, b'\xff')


def build_font_image(sym, han, small, header):
    img = bytearray(b'\xff' * (FONT_END - FONT_BASE))
    for base, blob in ((FONT_BASE, header), (SYM_BASE, sym), (HAN_BASE, han), (SMALL_BASE, small)):
        o = base - FONT_BASE
        img[o:o + len(blob)] = blob
    assert len(sym) <= SYM_SIZE and len(han) <= HAN_SIZE and len(small) <= SMALL_SIZE
    return bytes(img)


# ---------------- verification ----------------
def verify(src, font_img, py_img):
    # fonts
    sym = font_img[SYM_BASE - FONT_BASE:]
    han = font_img[HAN_BASE - FONT_BASE:]
    small = font_img[SMALL_BASE - FONT_BASE:]
    n = 0
    for r in list(SYM_ROWS) + list(HAN_ROWS):
        for c in range(1, COLS + 1):
            a = SRC_BIG + ((r - 1) * COLS + (c - 1)) * 32
            want = src[a:a + 32]
            if r in SYM_ROWS:
                got = sym[((r - 1) * COLS + c - 1) * 32:][:32]
            else:
                got = unpack12(han[((r - 16) * COLS + c - 1) * HAN_GLYPH:][:HAN_GLYPH])
            assert got == want, ("big", r, c)
            b = SRC_SMALL + ((r - 1) * COLS + (c - 1)) * 8
            assert small[small_index(r, c) * 8:][:8] == src[b:b + 8], ("small", r, c)
            n += 1
    # rows that were dropped must be empty in the source (10..15 only; row 88+ is spill-over)
    for r in range(10, 16):
        for c in range(1, COLS + 1):
            a = SRC_BIG + ((r - 1) * COLS + (c - 1)) * 32
            assert not any(src[a:a + 32]) and not any(src[SRC_SMALL + ((r - 1) * COLS + c - 1) * 8:][:8]), ("dropped", r, c)
    # pinyin
    magic, ver, nrec, nent, hs, crc = struct.unpack_from('<4sHHHHI', py_img, 0)
    assert magic == b'CNP1' and nrec == SRC_PY_RECS
    payload = py_img[16:16 + nrec * 8 + nent * 2]
    assert crc32(payload) == crc
    data_base = SRC_PY + (SRC_PY_RECS + SRC_PY_PAD // 16) * 16
    for i in range(nrec):
        code, key, off, cnt = struct.unpack_from('<I8sHH', src, SRC_PY + i * 16)
        k5, noff, ncnt, _ = struct.unpack_from('<IHBB', payload, i * 8)
        s = key.rstrip(b'\0').decode().strip()
        assert unkey5(k5) == s and t9code(s) == code and noff * 2 == off and ncnt == cnt
        a = nrec * 8 + noff * 2
        assert payload[a:a + cnt * 2] == src[data_base + off:data_base + off + cnt * 2], s
    return n, nrec, nent


# ---------------- UF2 ----------------
def uf2(chunks):
    blocks = []
    for base, blob in chunks:
        assert base % 256 == 0 and len(blob) % 256 == 0
        for o in range(0, len(blob), 256):
            blocks.append((base + o, blob[o:o + 256]))
    out = bytearray()
    for i, (a, p) in enumerate(blocks):
        out += struct.pack('<8I', 0x0A324655, 0x9E5D5157, 0x2000, a, 256, i, len(blocks), 0x57755A57)
        out += p.ljust(476, b'\0') + struct.pack('<I', 0x0AB16F30)
    return bytes(out)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("dump", help="02-external-flash.bin of the 6.3.0 CN release")
    ap.add_argument("-o", "--out", default="out")
    a = ap.parse_args()
    src = open(a.dump, 'rb').read()
    assert len(src) == 0x200000, "expect a 2 MiB dump"

    sym, han, small = build_fonts(src)
    py_img, py_len = build_pinyin(src)
    py_crc = struct.unpack_from('<I', py_img, 12)[0]
    header = build_header(sym, han, small, py_len, py_crc)
    font_img = build_font_image(sym, han, small, header)
    n, nrec, nent = verify(src, font_img, py_img)
    print("verified lossless: %d glyphs (big+small), %d pinyin records, %d entries" % (n, nrec, nent))
    print("big symbols %d B, big hanzi %d B, small %d B, pinyin %d B" % (len(sym), len(han), len(small), py_len))

    os.makedirs(a.out, exist_ok=True)
    w = lambda name, b: open(os.path.join(a.out, name), 'wb').write(b)
    w("cnfont.bin", font_img)
    w("cnpinyin.bin", py_img)
    w("cnfont.uf2", uf2([(FONT_BASE, font_img)]))
    w("cnpinyin.uf2", uf2([(PINYIN_BASE, py_img)]))
    w("cnall.uf2", uf2([(PINYIN_BASE, py_img), (FONT_BASE, font_img)]))
    for f in sorted(os.listdir(a.out)):
        print("  %-14s %7d B" % (f, os.path.getsize(os.path.join(a.out, f))))


if __name__ == "__main__":
    sys.exit(main())
