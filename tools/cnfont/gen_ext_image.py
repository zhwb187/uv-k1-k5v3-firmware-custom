#!/usr/bin/env python3
"""Build a 2 MiB external-flash image for a one-shot install of several firmwares (UV Studio
"restore external flash", Service edition): Multiboot slots, per-slot firmware asset zones and
the Chinese font / pinyin data. Everything else is 0xFF; the calibration sector is left blank
(the restore skips it), slot 0 (the automatic Main backup) and the Multiboot state markers are
left blank so the firmware creates them itself on the first boot, as on a new install.

  gen_ext_image.py OUT.bin  CNFONT.bin CNPINYIN.bin  NAME:IMAGE.bin:ASSETS.bin [NAME:IMAGE.bin:ASSETS.bin ...]
  (the first firmware listed after the data files goes to slot 1, the next to slot 2, ...)
  Main = the firmware flashed to the internal flash through UV Studio: give it with --main.
"""
import argparse, struct, sys, zlib

FLASH = 0x200000
SLOT0, STRIDE, IMG_OFF = 0x020000, 0x20000, 0x1000
ASSET_BASE, ASSET_SIZE = 0x1CA000, 0x4000
INT_APP_SIZE = 0x1D800
FONT_BASE, FONT_BASE14, PINYIN_BASE = 0x195000, 0x18C000, 0x012000
APP_BASE, APP_STRIDE, APP_SLOTS = 0x102000, 0x2000, 64
APP_ASSET_OFF, APP_CODE_OFF = 0x100, 0x1000


def slot_header(name, version, image):
    assert len(image) <= INT_APP_SIZE
    h = struct.pack('<IHHII', 0x31424D46, 1, 1, len(image), zlib.crc32(image) & 0xFFFFFFFF)
    h += name.encode('ascii').ljust(16, b'\0') + version.encode('ascii').ljust(16, b'\0') + bytes(16)
    assert len(h) == 64
    return h


def put(img, addr, data):
    assert addr + len(data) <= FLASH
    cur = img[addr:addr + len(data)]
    assert all(b == 0xFF for b in cur), "overlap at %#x" % addr
    img[addr:addr + len(data)] = data


def check_pack(pack, image):
    magic, ver, hs, size, crc = struct.unpack_from('<4sHHII', pack, 0)
    assert magic == b'FWA1' and hs == 32 and len(pack) == 32 + size, "bad asset pack"
    assert zlib.crc32(pack[32:]) & 0xFFFFFFFF == crc, "asset pack CRC"
    assert pack[16:32] in image, "asset pack was built for another firmware image"
    assert len(pack) <= ASSET_SIZE


def install_apps(img, folder):
    """Write the .app blobs of `folder` into the app slots, in the order of z_install_list.txt
    (slot 0 = first line). Blob = 64 B header + code + assets; header at +0, assets at +0x100,
    code at +0x1000, exactly as the host installer / firmware loader expect."""
    import os, re
    names = []
    for line in open(os.path.join(folder, "z_install_list.txt"), encoding="utf-8-sig"):
        n = re.sub(r"\s*\*/\s*$", "", line).strip()     # tolerate a stray comment terminator
        if n:
            names.append(n)
    files = {f.lower(): f for f in os.listdir(folder) if f.lower().endswith(".app")}
    # the listed apps first, in the list's order; the other .app files after them, by name
    listed = set((n if n.lower().endswith(".app") else n + ".app").lower() for n in names)
    names += [files[k][:-4] for k in sorted(files) if k not in listed]
    assert len(names) <= APP_SLOTS, "more apps than slots"
    for slot, n in enumerate(names):
        f = files.get((n if n.lower().endswith(".app") else n + ".app").lower())
        assert f, "app %r from the list not found in %s" % (n, folder)
        blob = open(os.path.join(folder, f), 'rb').read()
        magic, hv, abi, api, code_size, code_crc = struct.unpack_from('<4sHBBII', blob, 0)
        asset_size = struct.unpack_from('<H', blob, 60)[0]
        assert magic == b'FAP1' and len(blob) == 64 + code_size + asset_size, f + ": bad blob"
        assert code_size <= 0x1000 and asset_size <= 0xF00, f + ": too big"
        code = blob[64:64 + code_size]
        assert zlib.crc32(code) & 0xFFFFFFFF == code_crc, f + ": code CRC"
        base = APP_BASE + slot * APP_STRIDE
        put(img, base + APP_CODE_OFF, code)
        if asset_size:
            put(img, base + APP_ASSET_OFF, blob[64 + code_size:])
        put(img, base, blob[:64])                                       # header last
        print("app slot %2d: %-12s %-14s code %4d B, assets %4d B" % (
            slot, f, blob[20:36].split(b'\0')[0].decode(), code_size, asset_size))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("out"); ap.add_argument("font"); ap.add_argument("pinyin")
    ap.add_argument("--main", required=True, help="NAME|IMAGE|ASSETS of the firmware flashed to the internal flash (asset zone 0)")
    ap.add_argument("--apps", help="folder with the .app files and z_install_list.txt")
    ap.add_argument("slots", nargs="+", help="NAME|IMAGE|ASSETS for slot 1, 2, ...")
    a = ap.parse_args()

    img = bytearray(b'\xff' * FLASH)
    font, pinyin = open(a.font, 'rb').read(), open(a.pinyin, 'rb').read()
    assert font[:4] in (b'CNF1', b'CNF2') and pinyin[:4] == b'CNP1'
    font_base = FONT_BASE if font[:4] == b'CNF1' else FONT_BASE14     # CNF2: the 14x14 font
    assert font_base + len(font) == ASSET_BASE
    put(img, font_base, font)
    put(img, PINYIN_BASE, pinyin)

    # Main: only its asset zone (the host restore erases it; the firmware re-creates slot 0 itself)
    mname, mimg, mpack = a.main.split('|')
    mimage, mpackd = open(mimg, 'rb').read(), open(mpack, 'rb').read()
    check_pack(mpackd, mimage)
    put(img, ASSET_BASE + 0 * ASSET_SIZE, mpackd)
    print("main (internal flash): %s, asset zone 0 <- %d B" % (mname, len(mpackd)))

    for n, spec in enumerate(a.slots, start=1):
        assert n <= 4, "at most 4 user slots"
        name, ifile, afile = spec.split('|')
        image, pack = open(ifile, 'rb').read(), open(afile, 'rb').read()
        check_pack(pack, image)
        base = SLOT0 + n * STRIDE
        put(img, base + IMG_OFF, image)
        put(img, base, slot_header(name, "v7.0.0 CN", image))          # header last, like the firmware does
        put(img, ASSET_BASE + n * ASSET_SIZE, pack)
        print("slot %d: %-10s image %6d B at %#x, asset zone %d <- %d B" % (n, name, len(image), base, n, len(pack)))

    if a.apps:
        install_apps(img, a.apps)

    open(a.out, 'wb').write(img)
    print("wrote %s (%d bytes)" % (a.out, len(img)))


if __name__ == "__main__":
    main()
