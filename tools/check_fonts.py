#!/usr/bin/env python3
"""Checks the baked fonts where src/ui.cpp puts them: no overlap in VRAM, every glyph at an even u.

A console draws glyphs that start at an odd u wrong; most emulators do not show it.
"""
import os
import re
import sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
sys.path.insert(0, os.path.join(ROOT, "madnight_engine", "tools"))
import font_baker  # noqa: E402

with open(os.path.join(ROOT, "src", "ui.cpp"), encoding="utf-8") as f:
    places = re.findall(r'\{"(FONTS/\w+\.FNT)", (\d+), (\d+), \d+\}', f.read())
if len(places) != 5:
    sys.exit(f"found {len(places)} fonts in src/ui.cpp, not 5")
bad, used = [], []
for name, x, y in places:
    with open(os.path.join(ROOT, "assets", *name.split("/")), "rb") as f:
        font = font_baker.read_fontbin(f.read())
    # the texture is 4bpp: four texels to a VRAM pixel
    x0, y0, x1, y1 = int(x), int(y), int(x) + len(font["atlas"][0]) // 4, int(y) + len(font["atlas"])
    print(f"{name}: x {x0}..{x1 - 1}, y {y0}..{y1 - 1}")
    odd = [chr(c) for c, g in font["glyphs"].items() if g[0] & 1]
    if odd:
        bad.append(f"{name}: odd u for {' '.join(odd)}")
    bad += [f"{name} runs into {n}" for n, a0, b0, a1, b1 in used if x0 < a1 and a0 < x1 and y0 < b1 and b0 < y1]
    used.append((name, x0, y0, x1, y1))
sys.exit("\n".join(bad) or None)
