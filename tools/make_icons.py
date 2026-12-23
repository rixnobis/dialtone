#!/usr/bin/env python3
# Draws the UI's icons from shapes (no source images): 13 pixels high, flat colours, then the same black
# outline the text has. tools/make_fonts.sh bakes them into ICON.FNT.
#   python3 -I tools/make_icons.py OUTDIR
from PIL import Image, ImageDraw, ImageFont
import os, sys
LATO = os.environ.get("LATO", "/usr/share/fonts/truetype/lato/Lato-Black.ttf")
O = sys.argv[1]; S = 8; DARK = (58, 56, 72); EDGE = (16, 10, 12); LIGHT = (232, 230, 220)
PAL = [DARK, LIGHT, (110, 160, 255), (255, 96, 88), (72, 208, 150), (240, 130, 200), (255, 190, 48), (96, 200, 96), (150, 146, 150), (214, 60, 48)]
F = ImageFont.truetype(LATO, 9 * S)
def start(w=13): im = Image.new("RGBA", (w * S, 13 * S), (0, 0, 0, 0)); return im, ImageDraw.Draw(im)
def save(im, name):
    w, h = im.size[0] // S, 13; out = Image.new("RGBA", (w, h))
    sm = im.resize((w, h), Image.BOX)
    for y in range(h):
        for x in range(w):
            r, g, b, a = sm.getpixel((x, y))
            if a >= 128: out.putpixel((x, y), min(PAL, key=lambda c: (c[0]-r)**2 + (c[1]-g)**2 + (c[2]-b)**2) + (255,))
    # one pixel of outline all round
    full = Image.new("RGBA", (w + 2, h + 2)); on = {(x + 1, y + 1) for x in range(w) for y in range(h) if out.getpixel((x, y))[3]}
    for x, y in on:
        for n in ((x - 1, y), (x + 1, y), (x, y - 1), (x, y + 1)):
            full.putpixel(n, EDGE + (255,))
    full.paste(out, (1, 1), out); full.save(f"{O}/{name}.png")
def s(*v): return [int(x * S) for x in v]
def pad(name, draw):
    im, d = start(); d.ellipse(s(0, 0, 13, 13), fill=DARK); draw(d); save(im, name)
pad("cross", lambda d: (d.line(s(4, 4, 9, 9), fill=PAL[2], width=int(1.6*S)), d.line(s(9, 4, 4, 9), fill=PAL[2], width=int(1.6*S))))
pad("circle", lambda d: d.ellipse(s(3, 3, 10, 10), outline=PAL[3], width=int(1.5*S)))
pad("square", lambda d: d.rectangle(s(3.5, 3.5, 9.5, 9.5), outline=PAL[5], width=int(1.4*S)))
pad("triangle", lambda d: d.polygon(s(6.5, 2, 11, 9.6, 2, 9.6), outline=PAL[4], width=int(1.5*S)))
def pill(name, text, w):
    im, d = start(w); d.rounded_rectangle(s(0, 1, w, 12), radius=3 * S, fill=LIGHT)
    d.text((w * S / 2, 6.6 * S), text, font=F, fill=DARK, anchor="mm"); save(im, name)
for t in ("L1", "R1", "L2", "R2"): pill(t.lower(), t, 16)
im, d = start(20); d.rounded_rectangle(s(0, 3, 20, 11), radius=2*S, fill=LIGHT); d.rectangle(s(6, 5.5, 14, 8.5), fill=DARK); save(im, "select")
im, d = start(20); d.rounded_rectangle(s(0, 2, 20, 12), radius=3*S, fill=LIGHT); d.polygon(s(7, 4, 14, 7, 7, 10), fill=DARK); save(im, "start")
def handset(d, c, dy=0):
    d.rounded_rectangle(s(1, 5+dy, 12, 8+dy), radius=int(1.5*S), fill=c); d.rounded_rectangle(s(1, 5+dy, 4.4, 11+dy), radius=S, fill=c); d.rounded_rectangle(s(8.6, 5+dy, 12, 11+dy), radius=S, fill=c)
im, d = start(); handset(d, PAL[6], 1); d.arc(s(3, 0.4, 10, 7), 200, 340, fill=PAL[6], width=int(1.3*S)); save(im, "ring")
im, d = start(); d.ellipse(s(0, 0, 13, 13), fill=PAL[7]); d.text((6.5*S, 6.5*S), "$", font=ImageFont.truetype(LATO, 11*S), fill=LIGHT, anchor="mm"); save(im, "sold")
im, d = start(); d.ellipse(s(0, 0, 13, 13), fill=PAL[8]); d.rectangle(s(3, 5.5, 10, 7.5), fill=LIGHT); save(im, "nosale")
im, d = start(); d.ellipse(s(0, 0, 13, 13), fill=PAL[9]); d.line(s(4, 4, 9, 9), fill=LIGHT, width=int(1.8*S)); d.line(s(9, 4, 4, 9), fill=LIGHT, width=int(1.8*S)); save(im, "dud")
im, d = start(); d.arc(s(1.5, 1, 11.5, 12), 180, 360, fill=LIGHT, width=int(1.6*S)); d.rounded_rectangle(s(0.5, 6, 4, 11), radius=S, fill=PAL[6]); d.rounded_rectangle(s(9, 6, 12.5, 11), radius=S, fill=PAL[6]); d.line(s(11, 11, 7, 12.4), fill=LIGHT, width=int(1.2*S)); save(im, "boss")
im, d = start(11); d.rectangle(s(0.5, 5.7, 7, 7.9), fill=LIGHT); d.polygon(s(5.5, 2.6, 10.8, 6.8, 5.5, 11), fill=LIGHT); save(im, "arrow")
im, d = start(7); d.polygon(s(4.4, 2.6, 7, 2.6, 2.6, 13, 0, 13), fill=LIGHT); save(im, "slash") # the font's own is a pixel wide and breaks up on a TV
