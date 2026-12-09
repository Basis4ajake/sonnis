#!/usr/bin/env python3
"""Generates meta/banner.wav, the short two-note chime played with the CIA
Home Menu banner (committed, so CI doesn't need ffmpeg). The banner image and
the app icon are drawn by tools/make_art.py.

Usage: python3 tools/make_banner.py   (needs ffmpeg)
"""
import pathlib
import subprocess

ROOT = pathlib.Path(__file__).resolve().parent.parent
META = ROOT / "meta"


def banner_wav():
    # Two soft notes (E5, B5) with fade-out: a gentle "ready" chime.
    expr = ("0.35*sin(2*PI*659.25*t)*exp(-4*t)*lt(t\\,0.35)"
            "+0.35*sin(2*PI*987.77*t)*exp(-3*(t-0.25))*gte(t\\,0.25)")
    subprocess.run(["ffmpeg", "-loglevel", "error", "-y", "-f", "lavfi",
                    "-i", f"aevalsrc={expr}:s=22050:d=1.2",
                    "-ac", "1", "-sample_fmt", "s16", str(META / "banner.wav")],
                   check=True)


if __name__ == "__main__":
    META.mkdir(exist_ok=True)
    banner_wav()
    print("wrote meta/banner.wav")
