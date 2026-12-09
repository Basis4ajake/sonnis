#!/usr/bin/env python3
"""Draws Sonnis's logo art and writes the committed PNGs:

  icon.png          48x48 Home Menu / Homebrew Launcher icon (SMDH)
  meta/banner.png   256x128 CIA banner shown on the top screen
  meta/logo.png     768x384 README header (the banner drawn at 3x)

The design is original: a chunky 3D "S" wearing headphones over a sky and a
green hill, lettered in Fredoka. No third-party characters, logos or artwork.

Fredoka is licensed under the SIL Open Font License 1.1. It is not committed
here; only the rendered PNGs are. Download it from the Google Fonts
repository (ofl/fredoka/Fredoka[wdth,wght].ttf) and pass its path.

Needs Pillow and Playwright with Chromium. Run from anywhere:
  python3 tools/make_art.py --font /path/to/Fredoka.ttf
"""
import argparse
import base64
import io
import pathlib
import sys

from PIL import Image
from playwright.sync_api import sync_playwright

ROOT = pathlib.Path(__file__).resolve().parent.parent

INK = "#1D1B2E"        # outlines
RED, RED_DK = "#F2433E", "#9C1C24"
YELLOW, YELLOW_DK = "#FFCB2E", "#C98A00"
GREEN, GREEN_DK = "#45C64B", "#1F7A2C"
BLUE, BLUE_DK = "#3A8EF0", "#1C4F9E"
SKY_TOP, SKY_BOTTOM = "#7FD8FF", "#3C8FE6"


def extruded_text(text, x, y, size, fill, dark, outline, depth, anchor="middle",
                  spacing=0):
    """Text with a stepped 3D extrusion down-right and a thick outline."""
    common = (f'font-family="Fredoka" font-weight="700" font-size="{size}" '
              f'text-anchor="{anchor}" letter-spacing="{spacing}" '
              f'stroke="{INK}" stroke-width="{outline}" stroke-linejoin="round" '
              f'paint-order="stroke"')
    layers = []
    steps = max(1, round(depth / 0.6))
    for i in range(steps, 0, -1):
        d = depth * i / steps
        layers.append(f'<text x="{x + d * 0.7:.2f}" y="{y + d:.2f}" fill="{dark}" '
                      f'{common}>{text}</text>')
    layers.append(f'<text x="{x}" y="{y}" fill="{fill}" {common}>{text}</text>')
    return "\n".join(layers)


def emblem(cx, cy, s):
    """The S wearing headphones, centred on (cx, cy); s=1 is 96 units tall."""
    ink = 3.2
    return f'''
<g transform="translate({cx} {cy}) scale({s}) translate(-48 -48)">
  <path d="M21 56 A27 27 0 0 1 75 56" fill="none" stroke="{INK}" stroke-width="11"
        stroke-linecap="round"/>
  <path d="M21 56 A27 27 0 0 1 75 56" fill="none" stroke="#3B3A55" stroke-width="5.5"
        stroke-linecap="round"/>
  <path d="M27 40 A24 24 0 0 1 48 30" fill="none" stroke="#7C7AA6" stroke-width="2"
        stroke-linecap="round"/>
  {extruded_text("S", 48, 82, 64, RED, RED_DK, 7, 4)}
  <rect x="11" y="50" width="16" height="26" rx="7" fill="{YELLOW}" stroke="{INK}"
        stroke-width="{ink}"/>
  <rect x="69" y="50" width="16" height="26" rx="7" fill="{YELLOW}" stroke="{INK}"
        stroke-width="{ink}"/>
  <rect x="14.5" y="53" width="4" height="14" rx="2" fill="#FFF3B8"/>
  <rect x="72.5" y="53" width="4" height="14" rx="2" fill="#FFF3B8"/>
</g>'''


def note(x, y, s, fill="#FFFFFF"):
    """A beamed pair of eighth notes, outlined."""
    return f'''
<g transform="translate({x} {y}) scale({s})" stroke="{INK}" stroke-width="2.2"
   stroke-linejoin="round" paint-order="stroke" fill="{fill}">
  <path d="M6 2 L20 -2 L20 18 A4.5 3.6 0 1 1 17 15 L17 5 L9 7 L9 21 A4.5 3.6 0 1 1 6 18 Z"/>
</g>'''


def cloud(x, y, s):
    return f'''
<g transform="translate({x} {y}) scale({s})" fill="#FFFFFF" stroke="#BFE6FF" stroke-width="1.5">
  <path d="M0 10 a8 8 0 0 1 8-8 a10 10 0 0 1 18-2 a8 8 0 0 1 10 10 z"/>
</g>'''


def sky_defs():
    return f'''<defs>
  <linearGradient id="sky" x1="0" y1="0" x2="0" y2="1">
    <stop offset="0" stop-color="{SKY_TOP}"/><stop offset="1" stop-color="{SKY_BOTTOM}"/>
  </linearGradient>
  <linearGradient id="hill" x1="0" y1="0" x2="0" y2="1">
    <stop offset="0" stop-color="#6EDB5F"/><stop offset="1" stop-color="{GREEN}"/>
  </linearGradient>
</defs>'''


def icon_svg():
    # Full-bleed: the SMDH icon has no transparency.
    return f'''<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 96 96" width="96" height="96">
{sky_defs()}
<rect width="96" height="96" fill="url(#sky)"/>
<ellipse cx="48" cy="118" rx="72" ry="34" fill="url(#hill)" stroke="{GREEN_DK}" stroke-width="3"/>
{emblem(48, 48, 1.0)}
</svg>'''


def word_svg(x, y, size, outline, depth):
    """"Sonnis" with each letter in its own colour, kerned naturally."""
    letters = [("S", RED, RED_DK), ("o", YELLOW, YELLOW_DK), ("n", GREEN, GREEN_DK),
               ("n", BLUE, BLUE_DK), ("i", RED, RED_DK), ("s", YELLOW, YELLOW_DK)]
    common = (f'font-family="Fredoka" font-weight="700" font-size="{size}" '
              f'stroke="{INK}" stroke-width="{outline}" stroke-linejoin="round" '
              f'paint-order="stroke"')
    layers = []
    steps = max(1, round(depth / 0.6))
    for i in list(range(steps, 0, -1)) + [0]:
        d = depth * i / steps
        spans = "".join(f'<tspan fill="{dk if i else c}">{ch}</tspan>' for ch, c, dk in letters)
        layers.append(f'<text x="{x + d * 0.7:.2f}" y="{y + d:.2f}" {common}>{spans}</text>')
    return "\n".join(layers)


def banner_svg():
    return f'''<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 256 128" width="256" height="128">
{sky_defs()}
<rect width="256" height="128" fill="url(#sky)"/>
{cloud(150, 10, 0.9)}{cloud(214, 24, 0.65)}{cloud(8, 12, 0.6)}
<ellipse cx="60" cy="150" rx="120" ry="44" fill="url(#hill)" stroke="{GREEN_DK}" stroke-width="3"/>
<ellipse cx="210" cy="160" rx="110" ry="46" fill="url(#hill)" stroke="{GREEN_DK}" stroke-width="3"/>
{emblem(54, 62, 0.92)}
{word_svg(102, 68, 38, 5.5, 3)}
<text x="104" y="92" font-family="Fredoka" font-weight="600" font-size="11.5"
      fill="#FFFFFF" stroke="{INK}" stroke-width="3.5" stroke-linejoin="round"
      paint-order="stroke">Sonos remote for 2DS/3DS</text>
{note(226, 12, 0.7)}
</svg>'''


def render(page, svg, width, height, scale):
    """Renders the SVG at width*scale x height*scale and returns a PIL image."""
    page.set_viewport_size({"width": width * scale, "height": height * scale})
    page.set_content(f'''<html><head><style>{page.font_css}
      html,body{{margin:0;background:transparent}} svg{{display:block}}</style></head>
      <body>{svg.replace(f'width="{width}" height="{height}"',
                         f'width="{width * scale}" height="{height * scale}"', 1)}</body></html>''')
    page.evaluate("document.fonts.ready")
    png = page.screenshot(clip={"x": 0, "y": 0, "width": width * scale,
                                "height": height * scale})
    return Image.open(io.BytesIO(png)).convert("RGB")


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--font", required=True, help="path to the Fredoka TTF")
    ap.add_argument("--chromium", help="Chromium binary, if Playwright has none of its own")
    args = ap.parse_args()
    font = pathlib.Path(args.font)
    if not font.is_file() or font.stat().st_size > 5 * 1024 * 1024:
        print(f"font not found or unexpectedly large: {font}", file=sys.stderr)
        return 1
    b64 = base64.b64encode(font.read_bytes()).decode()
    css = ("@font-face{font-family:Fredoka;font-weight:300 700;"
           f"src:url(data:font/ttf;base64,{b64}) format('truetype');}}")

    with sync_playwright() as p:
        browser = p.chromium.launch(executable_path=args.chromium)
        page = browser.new_page()
        page.font_css = css
        # Draw large, then downsample: cleaner edges than rendering at 48 px.
        # RGBA (fully opaque) to match what the SMDH icon tool was given before.
        render(page, icon_svg(), 96, 96, 8).resize((48, 48), Image.LANCZOS) \
            .convert("RGBA").save(ROOT / "icon.png", optimize=True)
        banner = render(page, banner_svg(), 256, 128, 6)
        banner.resize((256, 128), Image.LANCZOS).save(ROOT / "meta" / "banner.png", optimize=True)
        banner.resize((768, 384), Image.LANCZOS).save(ROOT / "meta" / "logo.png", optimize=True)
        browser.close()
    print("wrote icon.png, meta/banner.png, meta/logo.png")
    return 0


if __name__ == "__main__":
    sys.exit(main())
