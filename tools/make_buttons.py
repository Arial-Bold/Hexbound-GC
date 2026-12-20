#!/usr/bin/env python3
"""Builds source/ui_buttons.c: the GameCube button icons (SmashWiki's "Button icons (GCN)",
by Toomai Glittershine, CC BY-SA 4.0, in tools/buttons/) packed into one RGB5A3 texture
atlas that GX reads directly. Needs rsvg-convert and Pillow.
    python3 tools/make_buttons.py"""
import os, re, subprocess, io, sys
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(HERE, 'buttons')
OUT = os.path.join(HERE, '..', 'source', 'ui_buttons.c')
CELL, COLS = 48, 8
names = sorted(f[len('ButtonIcon-GCN-'):-4] for f in os.listdir(SRC) if f.endswith('.svg'))
rows = (len(names) + COLS - 1) // COLS
W, H = CELL * COLS, CELL * rows
atlas = Image.new('RGBA', (W, H), (0, 0, 0, 0))
# The face buttons' letters are moulded in a darker shade of the button, which is lost at
# the size of the hints bar: they're drawn in white on A, B and Z, and near-black on X and Y
LETTERS = {'A': ('path4204', 'path4222'), 'B': ('path4204', 'path4222'), 'Z': ('path4164', 'path4175'),
           'X': ('path4320', 'path4325'), 'Y': ('path4320', 'path4325')}
LETTER_INK = {'A': '#ffffff', 'B': '#ffffff', 'Z': '#ffffff', 'X': '#262626', 'Y': '#262626'}
def recolour(svg, pid, col):
    # the fill in the style of the element with this id (the id comes before or after the style)
    svg = re.sub(r'(<path(?=[^>]*\bid="%s")[^>]*?fill:)#[0-9a-fA-F]{6}' % pid, r'\g<1>' + col, svg, count=1, flags=re.S)
    return svg
for i, n in enumerate(names):
    svg = open(os.path.join(SRC, 'ButtonIcon-GCN-%s.svg' % n), encoding='utf-8').read()
    if n == 'Start-Pause':   # its black "START/PAUSE" lettering would vanish on the dark hints bar
        svg = svg.replace('fill:#000000', 'fill:#c9cdd8')
    for pid in LETTERS.get(n, ()):
        svg = recolour(svg, pid, LETTER_INK[n])
    png = subprocess.run(['rsvg-convert', '-w', str(CELL * 4), '-h', str(CELL * 4)], input=svg.encode('utf-8'), capture_output=True, check=True).stdout
    im = Image.open(io.BytesIO(png)).convert('RGBA')
    if n in LETTERS:
        # one button alone: cropped to its own shape and scaled to fill the cell, so B, X, Y
        # and Z show as large as A (the art keeps the controller's sizes, and B was a dot)
        im = im.crop(im.getbbox()); w, h = im.size; k = (CELL - 2) / max(w, h)
        im = im.resize((max(1, round(w * k)), max(1, round(h * k))), Image.LANCZOS)
        cell = Image.new('RGBA', (CELL - 2, CELL - 2), (0, 0, 0, 0)); cell.paste(im, ((CELL - 2 - im.size[0]) // 2, (CELL - 2 - im.size[1]) // 2)); im = cell
    else:
        im = im.resize((CELL - 2, CELL - 2), Image.LANCZOS)
    atlas.paste(im, ((i % COLS) * CELL + 1, (i // COLS) * CELL + 1))
px = atlas.load()
def rgb5a3(r, g, b, a):
    if a >= 0xF8: return 0x8000 | (r >> 3) << 10 | (g >> 3) << 5 | (b >> 3)
    return (a >> 5) << 12 | (r >> 4) << 8 | (g >> 4) << 4 | (b >> 4)
data = bytearray()
for ty in range(0, H, 4):
    for tx in range(0, W, 4):
        for y in range(4):
            for x in range(4):
                v = rgb5a3(*px[tx + x, ty + y]); data += bytes((v >> 8, v & 255))
ident = lambda n: 'BTN_' + n.upper().replace('-', '_')
with open(OUT, 'w') as f:
    f.write('/* ui_buttons.c - made by tools/make_buttons.py: do not edit.\n * GameCube button icons from SmashWiki (Toomai Glittershine), CC BY-SA 4.0. */\n')
    f.write('#include "ui_buttons.h"\n')
    f.write('const int btn_atlas_w = %d, btn_atlas_h = %d, btn_cell = %d, btn_cols = %d;\n' % (W, H, CELL, COLS))
    f.write('const unsigned char btn_atlas[%d] __attribute__((aligned(32))) = {\n' % len(data))
    for i in range(0, len(data), 24): f.write(','.join(str(b) for b in data[i:i + 24]) + ',\n')
    f.write('};\n')
with open(OUT.replace('.c', '.h'), 'w') as f:
    f.write('/* ui_buttons.h - made by tools/make_buttons.py: the button icon atlas */\n#pragma once\n')
    f.write('extern const int btn_atlas_w, btn_atlas_h, btn_cell, btn_cols;\nextern const unsigned char btn_atlas[];\n')
    f.write('enum {\n' + ''.join('\t%s,\n' % ident(n) for n in names) + '\tBTN_COUNT\n};\n')
print(len(names), 'icons,', W, 'x', H, ',', len(data), 'bytes')
