#!/usr/bin/env python3
"""Self-test for tools/verify_release.py with synthetic artifacts.

The real artifacts need devkitARM; CI checks those. This makes sure the
checker itself rejects what it must, on any PC with Python 3.
"""
import io
import os
import struct
import sys
import zipfile

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tools"))
import verify_release as v  # noqa: E402

failed = 0
checks = 0


def check(cond, what):
    global failed, checks
    checks += 1
    if not cond:
        failed += 1
        print("  FAIL " + what)


def smdh(title):
    b = bytearray(0x36C0)
    b[0:4] = b"SMDH"
    t = title.encode("utf-16-le")
    for i in range(16):
        b[8 + i * 0x200:8 + i * 0x200 + len(t)] = t
    return bytes(b)


def threedsx(body, title="Sonnis"):
    icon = smdh(title)
    hdr = bytearray(0x2C)
    hdr[0:4] = b"3DSX"
    struct.pack_into("<H", hdr, 4, 0x2C)
    data = bytes(hdr) + body
    struct.pack_into("<II", hdr, 0x20, len(data), len(icon))
    return bytes(hdr) + body + icon


GOOD = threedsx(b"...not available in this build...Sonnis/1.2.3 (Nintendo 3DS)...")


def cia(code, title="Sonnis", count=1, extra=b""):
    """A minimal unencrypted, uncompressed-.code CIA (one content, an NCCH)."""
    icon = smdh(title)
    files = [(".code", code), ("icon", icon)]
    body = bytearray()
    entries = bytearray()
    for i, (n, d) in enumerate(files):
        entries += n.encode().ljust(8, b"\0") + struct.pack("<II", len(body), len(d))
        body += d + b"\0" * (-len(d) % 0x200)
    exefs = bytes(entries).ljust(0x200, b"\0") + bytes(body)
    ncch = bytearray(0x200) + exefs
    ncch[0x100:0x104] = b"NCCH"
    ncch[0x18F] = 0x04  # NoCrypto
    struct.pack_into("<II", ncch, 0x1A0, 1, len(exefs) // 0x200)
    ncch = bytes(ncch)
    tmd = bytearray(4 + 0x13C + 0xC4 + 64 * 0x24 + 0x30)
    struct.pack_into(">I", tmd, 0, 0x10004)
    body_off = 4 + 0x13C
    struct.pack_into(">H", tmd, body_off + 0x9E, count)
    chunk = body_off + 0xC4 + 64 * 0x24
    struct.pack_into(">HQ", tmd, chunk + 6, 0, len(ncch))
    head = bytearray(0x2040)
    struct.pack_into("<IHHIIIIQ", head, 0, 0x2020, 0, 0, 0, 0, len(tmd), 0, len(ncch) + len(extra))
    tmd_off = 0x2040
    pad = b"\0" * (-(tmd_off + len(tmd)) % 64)
    return bytes(head) + bytes(tmd) + pad + ncch + extra


def zipped(files):
    out = io.BytesIO()
    with zipfile.ZipFile(out, "w") as z:
        for name, data in files.items():
            z.writestr(name, data)
    return out.getvalue()


def problems(name, data, version="1.2.3", dev=False):
    return v.check_bytes(name, data, version, dev)


def main():
    devnull = open(os.devnull, "w")
    sys.stdout, real = devnull, sys.stdout
    try:
        check(problems("a.3dsx", GOOD) == [], "clean release 3dsx passes")
        for m in v.DEV_MARKERS + v.SOUND_MARKERS:
            bad = threedsx(b"not available in this build Sonnis/1.2.3 (Nintendo 3DS) " + m)
            check(problems("a.3dsx", bad) != [], "marker %r is caught" % m)
        check(problems("a.3dsx", threedsx(b"Sonnis/1.2.3 (Nintendo 3DS)")) != [], "missing release marker is caught")
        check(problems("a.3dsx", threedsx(b"not available in this build Sonnis/1.2.3 (Nintendo 3DS)", "Sonnis (dev)")) != [],
              "dev title is caught")
        check(problems("a.3dsx", GOOD, version="9.9.9") != [], "wrong version is caught")
        check(problems("a.3dsx", b"NOPE") != [], "non-3dsx is rejected")
        check(problems("a.cia", b"\0" * 64) != [], "garbage cia is rejected, not crashed on")
        check(problems("a.cia", b"") != [], "empty cia is rejected")
        check(v.check_bytes("a.3dsx", threedsx(b"luma/dumps /install X-Sonnis-Token dev endpoints "
                                                b"press Y to allow sonnis/sounds dspfirm.cdc"), None, True) == [],
              "--expect-dev accepts a dev build")
        check(v.check_bytes("a.3dsx", GOOD, None, True) != [], "--expect-dev rejects a release build")

        ok = {"README.md": "r", "LICENSE": "l", "3ds/sonnis/sonnis.3dsx": GOOD}
        check(problems("z.zip", zipped(ok)) == [], "clean zip passes")
        check(problems("z.zip", zipped(dict(ok, **{"THIRD_PARTY_NOTICES.md": "n"}))) == [], "notices file allowed")
        for extra in ["3ds/sonnis/sonnis-dev.3dsx", "debug.log", "settings.ini", "sonnis.elf", "../evil",
                      "/abs", "3ds/sonnis/sounds/start.wav", "C:/x"]:
            check(problems("z.zip", zipped(dict(ok, **{extra: "x"}))) != [], "zip entry %r is rejected" % extra)
        check(problems("z.zip", zipped({"README.md": "r", "LICENSE": "l"})) != [], "zip without the app fails")
        dev_inside = dict(ok)
        dev_inside["3ds/sonnis/sonnis.3dsx"] = threedsx(b"not available in this build Sonnis/1.2.3 (Nintendo 3DS) luma/dumps")
        check(problems("z.zip", zipped(dev_inside)) != [], "dev code inside the zip's 3dsx is caught")
        check(problems("z.zip", b"PK not a zip") != [], "broken zip is rejected")
        # Truncated real-looking CIA headers fail cleanly, never with a traceback.
        hdr = bytearray(0x2100)
        struct.pack_into("<IHHIIIIQ", hdr, 0, 0x2020, 0, 0, 0, 0, 0x40, 0, 0x10)
        for cut in (0x2020, 0x2040, 0x2080, 0x2100):
            check(problems("a.cia", bytes(hdr[:cut])) != [], "truncated cia (%d bytes) is rejected" % cut)
        # Positive CIA cases: the .code inside the ExeFS is really inspected.
        rel = b"not available in this build Sonnis/1.2.3 (Nintendo 3DS)"
        check(problems("a.cia", cia(rel)) == [], "clean release cia passes")
        for m in v.DEV_MARKERS + v.SOUND_MARKERS:
            check(problems("a.cia", cia(rel + b" " + m)) != [], "cia with marker %r is caught" % m)
        check(problems("a.cia", cia(rel, "Sonnis (dev)")) != [], "cia with dev title is caught")
        check(problems("a.cia", cia(rel), version="9.9.9") != [], "cia with wrong version is caught")
        # Only content 0 is scanned, so a second content must not slip through.
        check(problems("a.cia", cia(rel, count=2, extra=b"luma/dumps")) != [], "cia with two contents is rejected")
        check(problems("a.cia", cia(rel, extra=b"luma/dumps")) != [], "cia with unscanned trailing content is rejected")
        # Encrypted and unknown-compression zip entries fail cleanly.
        raw = bytearray(zipped(ok))
        for sig, off in ((b"PK\x03\x04", 6), (b"PK\x01\x02", 8)):
            i = 0
            while True:
                i = raw.find(sig, i)
                if i < 0:
                    break
                raw[i + off] |= 0x01  # "encrypted" flag
                i += 4
        check(problems("z.zip", bytes(raw)) != [], "encrypted zip entry is reported, not a traceback")
        raw = bytearray(zipped(ok))
        for sig, off in ((b"PK\x03\x04", 8), (b"PK\x01\x02", 10)):
            i = 0
            while True:
                i = raw.find(sig, i)
                if i < 0:
                    break
                struct.pack_into("<H", raw, i + off, 99)
                i += 4
        check(problems("z.zip", bytes(raw)) != [], "unknown zip compression is reported, not a traceback")
        # Decompressor: hostile footers fail cleanly.
        for blob in [b"", b"\0" * 8, b"\xff" * 16, struct.pack("<II", 0xFF000010, 0x7FFFFFFF)]:
            try:
                v.blz_decompress(blob)
            except v.Bad:
                pass
            except Exception as e:  # anything else is a bug
                check(False, "blz_decompress(%r) raised %r" % (blob, e))
    finally:
        sys.stdout = real
    print("%-22s %5d checks, %d failed" % ("verify_release", checks, failed))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
