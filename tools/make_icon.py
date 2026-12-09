#!/usr/bin/env python3
"""Draws the app icon, icon.png (48x48 RGBA), from simple shapes.

The icon is used for the Homebrew Launcher SMDH (Makefile picks up icon.png)
and, scaled, in the CIA banner (tools/make_banner.py). It is an amber
loudspeaker with two sound waves on a rounded dark tile, in the app's default
"Midnight" theme colours. No fonts or external images are used.

The drawing is done at 8x and downscaled with Lanczos for smooth edges. The
output is deterministic: the same bytes on every run (no timestamps or other
PNG metadata).

Usage: python3 tools/make_icon.py   (needs Pillow), then
       python3 tools/make_banner.py to refresh meta/banner.png
"""
import math
import pathlib

from PIL import Image, ImageDraw

ROOT = pathlib.Path(__file__).resolve().parent.parent
SIZE = 48
SS = 8                      # supersampling factor
BG = (0x0E, 0x0E, 0x10, 255)
SURFACE = (0x1B, 0x1B, 0x1F, 255)
ACCENT = (0xF2, 0xB5, 0x44, 255)


def s(v):
    """Scale an icon-space coordinate (0..48) to the supersampled canvas."""
    return round(v * SS)


def arc(d, cx, cy, r, width, start, end, fill):
    """Thick arc with round caps; angles in degrees, 0 = right, clockwise."""
    box = (s(cx - r), s(cy - r), s(cx + r), s(cy + r))
    d.arc(box, start, end, fill=fill, width=s(width))
    mid = r - width / 2
    for a in (start, end):
        x = cx + mid * math.cos(math.radians(a))
        y = cy + mid * math.sin(math.radians(a))
        h = width / 2
        d.ellipse((s(x - h), s(y - h), s(x + h), s(y + h)), fill=fill)


def draw():
    img = Image.new("RGBA", (SIZE * SS, SIZE * SS), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    # Tile: dark outer rim, slightly lighter face.
    d.rounded_rectangle((s(1), s(1), s(47), s(47)), radius=s(10), fill=BG)
    d.rounded_rectangle((s(3), s(3), s(45), s(45)), radius=s(8.5), fill=SURFACE)
    # Speaker: magnet block plus flared cone.
    d.rounded_rectangle((s(9), s(19), s(16), s(29)), radius=s(1.5), fill=ACCENT)
    d.polygon([(s(15), s(19)), (s(24), s(11.5)), (s(24), s(36.5)), (s(15), s(29))],
              fill=ACCENT)
    # Sound waves.
    arc(d, 24, 24, 8.5, 3, -48, 48, ACCENT)
    arc(d, 24, 24, 15, 3, -50, 50, ACCENT)
    return img.resize((SIZE, SIZE), Image.LANCZOS)


if __name__ == "__main__":
    out = ROOT / "icon.png"
    # Fresh image (no info dict) and fixed options: identical bytes every run.
    draw().save(out, format="PNG", optimize=False, compress_level=9)
    print("wrote icon.png")
