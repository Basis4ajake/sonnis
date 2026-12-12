#!/usr/bin/env python3
"""Checks Sonnis release artifacts for development-only code.

Usage:
    python3 tools/verify_release.py [--version X.Y.Z] FILE...
    python3 tools/verify_release.py --expect-dev sonnis-dev.3dsx

FILE may be a .3dsx, a .cia or the release .zip (whose .3dsx / .cia are
checked too). Exit status 0 means every file passed.

What "passed" means, for each program image found:
  * none of the dev-only or sound-only markers below is present: the Wi-Fi
    upload and crash-dump endpoints (SONNIS_DEV), the dev token, and the
    optional sound-bite code (SONNIS_SOUND);
  * the release-only marker IS present (positive control: proves the scan
    looked at the real program text, not at compressed or encrypted bytes);
  * the title in the icon data is not the dev build's;
  * with --version, the program reports exactly that version.

A .cia stores the program LZ-compressed (meta/sonnis.rsf: EnableCompress),
so a plain grep of the file proves nothing. This script unpacks the CIA,
its NCCH and ExeFS, and decompresses .code before searching.

The ZIP must contain only the expected files, with safe paths.

--expect-dev inverts the program check: the markers must be found. CI runs
it on the dev build so that the marker list cannot silently go stale.

Standard library only; input files are treated as untrusted (every offset
and size is bounds-checked).
"""

import argparse
import io
import struct
import sys
import zipfile
import zlib

# Strings that exist only in dev (SONNIS_DEV) or sound (SONNIS_SOUND) builds.
# Keep in step with source/logserver.c, source/ui.c and source/sound.c;
# `--expect-dev` on a DEV=1 SOUND=1 build in CI catches a stale entry.
DEV_MARKERS = [
    b"luma/dumps",           # crash-dump directory served by GET /dumps
    b"/install",             # PUT /install (replaces the app)
    b"X-Sonnis-Token",       # dev endpoint authorisation
    b"dev endpoints",        # dev endpoint replies
    b"press Y to allow",     # dev arming hint on the Network log screen
]
SOUND_MARKERS = [
    b"sonnis/sounds",        # sound-bite folder (uploads and playback)
    b"dspfirm.cdc",          # DSP firmware the sound code loads
]
# Present only in release builds (the release log server's answer to a
# dev request). Proves the bytes searched are the real program text.
RELEASE_MARKER = b"not available in this build"
DEV_TITLE = "Sonnis (dev)"

# Exact contents allowed in the release ZIP.
ZIP_REQUIRED = {"3ds/sonnis/sonnis.3dsx", "README.md", "LICENSE"}
ZIP_OPTIONAL = {"THIRD_PARTY_NOTICES.md", "3ds/", "3ds/sonnis/"}

MAX_FILE = 64 * 1024 * 1024  # nothing here is anywhere near this big


class Bad(Exception):
    pass


def u16(b, o):
    if o < 0 or o + 2 > len(b):
        raise Bad("truncated (u16 at 0x%x)" % o)
    return struct.unpack_from("<H", b, o)[0]


def u32(b, o):
    if o < 0 or o + 4 > len(b):
        raise Bad("truncated (u32 at 0x%x)" % o)
    return struct.unpack_from("<I", b, o)[0]


def u64(b, o):
    if o < 0 or o + 8 > len(b):
        raise Bad("truncated (u64 at 0x%x)" % o)
    return struct.unpack_from("<Q", b, o)[0]


def piece(b, off, size, what):
    if off < 0 or size < 0 or off + size > len(b):
        raise Bad("%s out of bounds (0x%x + 0x%x > 0x%x)" % (what, off, size, len(b)))
    return b[off:off + size]


def align(x, a):
    return (x + a - 1) // a * a


# ---- SMDH (icon data: titles) ----------------------------------------------

def smdh_titles(smdh):
    if len(smdh) < 0x2040 or smdh[:4] != b"SMDH":
        raise Bad("no SMDH icon data")
    titles = set()
    for i in range(16):  # one 0x200-byte title block per language
        base = 8 + i * 0x200
        short = smdh[base:base + 0x80].decode("utf-16-le", "replace").split("\0")[0]
        if short:
            titles.add(short)
    return titles


# ---- .3dsx -------------------------------------------------------------------

def parse_3dsx(data):
    """Returns (program bytes, SMDH or None)."""
    if data[:4] != b"3DSX":
        raise Bad("not a 3DSX file")
    hdr = u16(data, 4)
    smdh = None
    if hdr >= 0x2C:  # extended header: SMDH offset and size
        off, size = u32(data, 0x20), u32(data, 0x24)
        if size:
            smdh = piece(data, off, size, "SMDH")
    # The code/rodata/data segments are stored uncompressed; searching the
    # whole file covers them.
    return data, smdh


# ---- .cia -> NCCH -> ExeFS -> .code ---------------------------------------------

def blz_decompress(comp):
    """3DS 'code' compression (backward LZSS), as used by makerom."""
    n = len(comp)
    if n < 8:
        raise Bad("compressed .code too short")
    top_bottom = u32(comp, n - 8)
    extra = u32(comp, n - 4)
    out_len = n + extra
    if out_len > MAX_FILE:
        raise Bad("decompressed .code too large")
    out = bytearray(out_len)
    out[:n] = comp
    index = n - ((top_bottom >> 24) & 0xFF)
    stop = n - (top_bottom & 0xFFFFFF)
    if stop < 0 or index > n or index < stop:
        raise Bad("bad .code compression footer")
    o = out_len
    while index > stop:
        index -= 1
        control = comp[index]
        for _ in range(8):
            if index <= stop or o <= 0:
                break
            if control & 0x80:
                if index < 2:
                    raise Bad("corrupt .code")
                index -= 2
                seg = comp[index] | (comp[index + 1] << 8)
                size = ((seg >> 12) & 15) + 3
                disp = (seg & 0x0FFF) + 2
                if o < size:
                    raise Bad("corrupt .code")
                for _ in range(size):
                    if o + disp >= out_len:
                        raise Bad("corrupt .code")
                    out[o - 1] = out[o + disp]
                    o -= 1
            else:
                if o < 1 or index < 1:
                    raise Bad("corrupt .code")
                index -= 1
                o -= 1
                out[o] = comp[index]
            control = (control << 1) & 0xFF
    return bytes(out)


def parse_ncch(ncch):
    """Returns (program bytes, SMDH or None) from an unencrypted NCCH."""
    if len(ncch) < 0x200 or ncch[0x100:0x104] != b"NCCH":
        raise Bad("content 0 is not an NCCH")
    flags7 = ncch[0x18F]
    if not flags7 & 0x04:
        raise Bad("NCCH is encrypted; cannot inspect it (homebrew CIAs are built with NoCrypto)")
    exh_size = u32(ncch, 0x180)
    compressed = False
    if exh_size:
        exh = piece(ncch, 0x200, 0x400, "extended header")
        compressed = bool(exh[0x0D] & 0x01)  # SCI flags: CompressExefsCode
    exefs_off = u32(ncch, 0x1A0) * 0x200
    exefs_size = u32(ncch, 0x1A4) * 0x200
    exefs = piece(ncch, exefs_off, exefs_size, "ExeFS")
    files = {}
    for i in range(10):
        e = piece(exefs, i * 16, 16, "ExeFS entry")
        name = e[:8].rstrip(b"\0").decode("ascii", "replace")
        off, size = struct.unpack_from("<II", e, 8)
        if name:
            files[name] = piece(exefs, 0x200 + off, size, "ExeFS file " + name)
    if ".code" not in files:
        raise Bad("ExeFS has no .code")
    code = files[".code"]
    if compressed:
        code = blz_decompress(code)
    return code, files.get("icon")


def parse_cia(data):
    hdr_size = u32(data, 0)
    cert_size, ticket_size, tmd_size, meta_size = (u32(data, o) for o in (8, 0xC, 0x10, 0x14))
    content_size = u64(data, 0x18)
    cert_off = align(hdr_size, 64)
    ticket_off = align(cert_off + cert_size, 64)
    tmd_off = align(ticket_off + ticket_size, 64)
    content_off = align(tmd_off + tmd_size, 64)
    if hdr_size != 0x2020 or content_off + content_size > len(data):
        raise Bad("not a CIA, or truncated")
    # TMD: signature type decides where the body starts; content chunk 0
    # holds the content's size and its "encrypted" type bit.
    sig = struct.unpack_from(">I", data, tmd_off)[0] if tmd_off + 4 <= len(data) else 0
    sig_len = {0x10000: 0x200 + 0x3C, 0x10001: 0x100 + 0x3C, 0x10002: 0x3C + 0x40,
               0x10003: 0x200 + 0x3C, 0x10004: 0x100 + 0x3C, 0x10005: 0x3C + 0x40}.get(sig)
    if sig_len is None:
        raise Bad("unknown TMD signature type 0x%x" % sig)
    body = tmd_off + 4 + sig_len
    count = struct.unpack_from(">H", data, body + 0x9E)[0]
    if count != 1:
        # Only content 0 is scanned, so any other content would go unchecked.
        raise Bad("CIA has %d contents; expected exactly 1" % count)
    chunk = body + 0xC4 + 64 * 0x24
    ctype = struct.unpack_from(">H", data, chunk + 6)[0]
    csize = struct.unpack_from(">Q", data, chunk + 8)[0]
    if ctype & 0x0001:
        raise Bad("CIA content 0 is encrypted; cannot inspect it")
    if csize != content_size:
        raise Bad("CIA content 0 size does not match the header")
    ncch = piece(data, content_off, csize, "CIA content 0")
    return parse_ncch(ncch)


# ---- checks ---------------------------------------------------------------------

def check_program(name, prog, smdh, version, expect_dev):
    problems = []
    found = [m.decode() for m in DEV_MARKERS + SOUND_MARKERS if m in prog]
    titles = smdh_titles(smdh) if smdh is not None else set()
    if expect_dev:
        missing = [m.decode() for m in DEV_MARKERS + SOUND_MARKERS if m not in prog]
        if missing:
            problems.append("dev build lacks markers %s: update the marker list" % missing)
        return problems
    if found:
        problems.append("dev-only or sound-only code present: %s" % ", ".join(found))
    if RELEASE_MARKER not in prog:
        problems.append("release marker not found: the program text was not searched correctly")
    if DEV_TITLE in titles:
        problems.append("icon title is the dev build's (%r)" % DEV_TITLE)
    if smdh is None:
        problems.append("no icon data (SMDH) found")
    if version:
        ua = b"Sonnis/" + version.encode() + b" (Nintendo 3DS)"
        if ua not in prog:
            problems.append("program does not report version %s" % version)
        if (version + "-dev").encode() in prog:
            problems.append("program reports a -dev version")
    return problems


def check_bytes(name, data, version, expect_dev, depth=0):
    if len(data) > MAX_FILE:
        return ["%s: larger than %d bytes" % (name, MAX_FILE)]
    low = name.lower()
    try:
        if low.endswith(".3dsx"):
            prog, smdh = parse_3dsx(data)
            what = "3dsx"
        elif low.endswith(".cia"):
            prog, smdh = parse_cia(data)
            what = "cia (decompressed .code: %d bytes)" % len(prog)
        elif low.endswith(".zip") and depth == 0:
            return check_zip(name, data, version, expect_dev)
        else:
            return ["%s: unknown artifact type" % name]
    except (Bad, struct.error, IndexError, ValueError) as e:
        return ["%s: %s" % (name, e or "malformed")]
    problems = check_program(name, prog, smdh, version, expect_dev)
    if not problems:
        print("ok   %s [%s]" % (name, what))
    return ["%s: %s" % (name, p) for p in problems]


def check_zip(name, data, version, expect_dev):
    problems = []
    try:
        z = zipfile.ZipFile(io.BytesIO(data))
    except (zipfile.BadZipFile, RuntimeError, NotImplementedError, ValueError, OSError) as e:
        return ["%s: cannot open zip: %s" % (name, e)]
    names = z.namelist()
    seen = set()
    for n in names:
        if n.startswith("/") or "\\" in n or ".." in n.split("/") or ":" in n:
            problems.append("%s: unsafe path in zip: %r" % (name, n))
        if n in seen:
            problems.append("%s: duplicate entry %r" % (name, n))
        seen.add(n)
        if n not in ZIP_REQUIRED and n not in ZIP_OPTIONAL:
            problems.append("%s: unexpected file in zip: %r" % (name, n))
    for req in sorted(ZIP_REQUIRED - seen):
        problems.append("%s: missing %r" % (name, req))
    total = sum(i.file_size for i in z.infolist())
    if total > MAX_FILE:
        return problems + ["%s: unpacks to more than %d bytes" % (name, MAX_FILE)]
    for n in names:
        if n.lower().endswith((".3dsx", ".cia")):
            try:
                data = z.read(n)
            except (zipfile.BadZipFile, RuntimeError, NotImplementedError, ValueError, OSError,
                    EOFError, zlib.error) as e:
                problems.append("%s: cannot read %r: %s" % (name, n, e))
                continue
            problems += check_bytes("%s!%s" % (name, n), data, version, expect_dev, depth=1)
    if not problems:
        print("ok   %s [zip: %s]" % (name, ", ".join(sorted(seen))))
    return problems


def main(argv):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--version", help="expected app version, e.g. 1.1.0")
    ap.add_argument("--expect-dev", action="store_true",
                    help="the files are DEV=1 SOUND=1 builds: require the markers instead")
    ap.add_argument("files", nargs="+")
    args = ap.parse_args(argv)
    problems = []
    for f in args.files:
        try:
            with open(f, "rb") as fh:
                data = fh.read(MAX_FILE + 1)
        except OSError as e:
            problems.append("%s: %s" % (f, e))
            continue
        problems += check_bytes(f, data, args.version, args.expect_dev)
    for p in problems:
        print("FAIL " + p)
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
