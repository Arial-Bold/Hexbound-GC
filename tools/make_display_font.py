#!/usr/bin/env python3
"""Builds source/ui_font_display.c: the display face for headings, names, numbers and
buttons (Teko SemiBold, SIL Open Font License, tools/fonts/Teko-OFL.txt), as an I8
texture atlas in the same UiFont form as the other fonts. Needs Pillow.
    python3 tools/make_display_font.py"""
import os
from PIL import Image, ImageFont, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, '..', 'source', 'ui_font_display.c')
PX = 32
font = ImageFont.truetype(os.path.join(HERE, 'fonts', 'Teko[wght].ttf'), PX)
try: font.set_variation_by_name('SemiBold')
except Exception: font.set_variation_by_axes([600])
asc, desc = font.getmetrics()
W = 512
glyphs = [(0, 0, 0, 0, 0, 0, 0)] * 256
cells = []
for code in range(32, 256):
    try: ch = bytes([code]).decode('cp1252')
    except UnicodeDecodeError: continue
    adv = font.getlength(ch)
    bb = font.getbbox(ch, anchor='ls')   # relative to the left of the baseline
    if bb[2] <= bb[0] or bb[3] <= bb[1] or ch == ' ':
        glyphs[code] = (0, 0, 0, 0, 0, 0, int(round(adv * 16))); continue
    w, h = bb[2] - bb[0] + 2, bb[3] - bb[1] + 2
    im = Image.new('L', (w, h), 0); d = ImageDraw.Draw(im)
    d.text((1 - bb[0], 1 - bb[1]), ch, font=font, fill=255, anchor='ls')
    cells.append((code, im, bb[0] - 1, bb[1] - 1, adv))
# pack in rows
x = y = rowh = 0; placed = []
for code, im, left, top, adv in cells:
    if x + im.width > W: x = 0; y += rowh + 1; rowh = 0
    placed.append((code, x, y, im, left, top, adv)); x += im.width + 1; rowh = max(rowh, im.height)
H = (y + rowh + 3) // 4 * 4
atlas = Image.new('L', (W, H), 0)
for code, gx, gy, im, left, top, adv in placed:
    atlas.paste(im, (gx, gy)); glyphs[code] = (gx, gy, im.width, im.height, left, top, int(round(adv * 16)))
px = atlas.load()
data = bytearray()
for ty in range(0, H, 4):
    for tx in range(0, W, 8):
        for yy in range(4):
            for xx in range(8): data.append(px[tx + xx, ty + yy])
# capitals centred on y the way gfx_text expects: (ascent - descent) * 0.45 = cap height / 2
cap = -font.getbbox('H', anchor='ls')[1]
asc_f = asc; desc_f = max(0, int(round(asc - cap / 0.9)))
with open(OUT, 'w') as f:
    f.write('/* ui_font_display.c - made by tools/make_display_font.py: do not edit.\n * Teko SemiBold, SIL Open Font License 1.1 (tools/fonts/Teko-OFL.txt). */\n#include "ui_assets.h"\n')
    f.write('static const UiGlyph font_display_glyphs[256] = {\n' + ''.join('\t{%d,%d,%d,%d,%d,%d,%d},\n' % g for g in glyphs) + '};\n')
    f.write('static const u8 font_display_tex[%d] __attribute__((aligned(32))) = {\n' % len(data))
    for i in range(0, len(data), 32): f.write(','.join(str(b) for b in data[i:i + 32]) + ',\n')
    f.write('};\n')
    f.write('const UiFont font_display = { font_display_tex, %d, %d, %d, %d, %d, font_display_glyphs };\n' % (W, H, PX, asc_f, desc_f))
print('atlas', W, H, 'asc', asc, 'cap', cap, 'desc field', desc_f)

# the HEXBOUND wordmark for the title screen, baked at the size it is drawn so it stays sharp
WF = ImageFont.truetype(os.path.join(HERE, "fonts", "Teko[wght].ttf"), 86)
try: WF.set_variation_by_name('Bold')
except Exception: WF.set_variation_by_axes([700])
bb = WF.getbbox('HEXBOUND', anchor='ls')
WW, WH = 368, 72
wm = Image.new('L', (WW, WH), 0); d = ImageDraw.Draw(wm)
tw_, th_ = bb[2] - bb[0], bb[3] - bb[1]
d.text(((WW - tw_) / 2 - bb[0], (WH - th_) / 2 - bb[1]), 'HEXBOUND', font=WF, fill=255, anchor='ls')
px = wm.load(); data = bytearray()
for ty in range(0, WH, 4):
    for tx in range(0, WW, 8):
        for yy in range(4):
            for xx in range(8): data.append(px[tx + xx, ty + yy])
with open(OUT, 'a') as f:
    f.write('/* the title wordmark, %dx%d I8 */\nconst u8 wordmark_tex[%d] __attribute__((aligned(32))) = {\n' % (WW, WH, len(data)))
    for i in range(0, len(data), 32): f.write(','.join(str(b) for b in data[i:i + 32]) + ',\n')
    f.write('};\nconst int wordmark_w = %d, wordmark_h = %d;\n' % (WW, WH))
print('wordmark', tw_, th_)
