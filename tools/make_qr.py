#!/usr/bin/env python3
"""Regenerate meta/install-qr.png, the QR code FBI scans to install Sonnis.

FBI (Remote Install -> Scan QR Code) downloads the URL in the code and
installs the CIA. The URL uses GitHub's "latest release" redirect, so the
image only needs regenerating if the repository or the asset name changes.
Every release must therefore keep attaching the CIA as exactly `sonnis.cia`.

Needs the `qrcode` package with Pillow:  pip install "qrcode[pil]"
Run from the repository root:            python3 tools/make_qr.py
"""
import os
import sys

import qrcode

URL = "https://github.com/Basis4ajake/sonnis/releases/latest/download/sonnis.cia"
OUT = os.path.join("meta", "install-qr.png")


def main() -> int:
    if not os.path.isdir("meta"):
        print("run from the repository root", file=sys.stderr)
        return 1
    # Medium error correction and a large module size: the 3DS camera is
    # low resolution, so a bigger, cleaner code scans more reliably.
    qr = qrcode.QRCode(error_correction=qrcode.constants.ERROR_CORRECT_M,
                       box_size=8, border=4)
    qr.add_data(URL)
    qr.make(fit=True)
    qr.make_image(fill_color="black", back_color="white").save(OUT)
    print(f"wrote {OUT} for {URL}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
