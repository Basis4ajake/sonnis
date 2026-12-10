#!/usr/bin/env python3
"""Regenerate meta/install-qr.png, the QR code FBI scans to install Sonnis.

FBI (Remote Install -> Scan QR Code) downloads the URL in the code and
installs the CIA. The URL uses GitHub's "latest release" redirect, so the
image only needs regenerating if the repository or the asset name changes.
Every release must therefore keep attaching the CIA as exactly `sonnis.cia`.

With --url and --out it draws any other link instead, for example a test
build's pre-release (docs/HARDWARE_TESTING.md, "Installing a test build by
QR code").

Needs the `qrcode` package with Pillow:  pip install "qrcode[pil]"
Run from the repository root:            python3 tools/make_qr.py
                                         python3 tools/make_qr.py --url URL --out FILE
"""
import argparse
import os
import sys

import qrcode

URL = "https://github.com/Basis4ajake/sonnis/releases/latest/download/sonnis.cia"
OUT = os.path.join("meta", "install-qr.png")


def write_qr(url: str, out: str) -> None:
    # Medium error correction and a large module size: the 3DS camera is
    # low resolution, so a bigger, cleaner code scans more reliably.
    qr = qrcode.QRCode(error_correction=qrcode.constants.ERROR_CORRECT_M,
                       box_size=8, border=4)
    qr.add_data(url)
    qr.make(fit=True)
    qr.make_image(fill_color="black", back_color="white").save(out)
    print(f"wrote {out} for {url}")


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--url", help="link to encode (default: the README's latest-release link)")
    ap.add_argument("--out", help="PNG to write (default: meta/install-qr.png)")
    args = ap.parse_args()
    if bool(args.url) != bool(args.out):
        print("give --url and --out together", file=sys.stderr)
        return 2
    if args.url:
        if not args.url.startswith(("http://", "https://")) or len(args.url) > 500:
            print("--url must be an http(s) link of at most 500 characters", file=sys.stderr)
            return 2
        write_qr(args.url, args.out)
        return 0
    if not os.path.isdir("meta"):
        print("run from the repository root", file=sys.stderr)
        return 1
    write_qr(URL, OUT)
    return 0


if __name__ == "__main__":
    sys.exit(main())
