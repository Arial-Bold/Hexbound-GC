# make_banner.py - draws Hexbound Legends' 96x32 GameCube banner (the game's hex mark and
# its title in Alegreya SC) and packs dist/opening.bnr.  python3 tools/make_banner.py
from PIL import Image, ImageDraw, ImageFont
import os, struct
HERE = os.path.dirname(os.path.abspath(__file__))
S = 0.8660254; K = 8; W, H = 96, 32
def font(px): return ImageFont.truetype(os.path.join(HERE, 'fonts', 'AlegreyaSC-Black.woff'), int(px * K))
def hexpts(cx, cy, r): return [(cx, cy - r), (cx + S * r, cy - .5 * r), (cx + S * r, cy + .5 * r), (cx, cy + r), (cx - S * r, cy + .5 * r), (cx - S * r, cy - .5 * r)]
def mark(d, ox, oy, sc):
    T = lambda p: ((ox + p[0] * sc) * K, (oy + p[1] * sc) * K)
    cx, cy, r = 120, 100, 92; y = 0
    for t, lc, rc in [(16, '#76571F', '#96702A'), (16, '#4B4C50', '#5F6066'), (16, '#3A5426', '#4C6B30')]:
        a = cy + .5 * r + y; b = cy + r + y
        d.polygon([T(p) for p in [(cx - S * r, a), (cx, b), (cx, b + t), (cx - S * r, a + t)]], fill=lc)
        d.polygon([T(p) for p in [(cx, b), (cx + S * r, a), (cx + S * r, a + t), (cx, b + t)]], fill=rc); y += t
    d.polygon([T(p) for p in hexpts(cx, cy, r)], fill='#D4A74A')
    d.polygon([T(p) for p in hexpts(cx, cy, r * .4)], fill='#E8E3D3')
im = Image.new('RGBA', (W * K, H * K), '#16201f')
ov = Image.new('RGBA', im.size, (0, 0, 0, 0)); g = ImageDraw.Draw(ov)
for x in range(0, W, 8): g.rectangle([x * K, 0, x * K + K - 1, H * K], fill=(255, 255, 255, 11))
for y in range(0, H, 8): g.rectangle([0, y * K, W * K, y * K + K - 1], fill=(255, 255, 255, 11))
im = Image.alpha_composite(im, ov); d = ImageDraw.Draw(im)
mh = 28; sc = mh / 260; mw = 240 * sc
mark(d, 3, (H - mh) / 2 + .5, sc)
x0 = 3 + mw + 3; avail = W - x0 - 2; px = 14
while True:
    f = font(px)
    if max(d.textlength('Hexbound', font=f), d.textlength('Legends', font=f)) / K <= avail: break
    px -= .25
for i, (word, col) in enumerate([('Hexbound', '#F1ECE0'), ('Legends', '#E9BE5C')]):
    bb = d.textbbox((0, 0), word, font=f); h = bb[3] - bb[1]
    y = (H * K / 2) + (-h - K * .6 if i == 0 else K * .6) - bb[1]
    d.text((x0 * K + 1 * K, y + K), word, font=f, fill='#000000a0')
    d.text((x0 * K, y), word, font=f, fill=col)
small = im.convert('RGB').resize((W, H), Image.LANCZOS)
small.save(os.path.join(HERE, 'banner.png'))
px_ = small.load(); img = bytearray()
for ty in range(8):
    for tx in range(24):
        for y in range(4):
            for x in range(4):
                r, g_, b = px_[tx * 4 + x, ty * 4 + y]
                img += struct.pack('>H', 0x8000 | (r >> 3) << 10 | (g_ >> 3) << 5 | (b >> 3))
def fld(s, n):
    b = s.encode('latin-1'); assert len(b) < n; return b + b'\0' * (n - len(b))
out = b'BNR1' + b'\0' * 0x1C + bytes(img) + fld('Hexbound Legends', 0x20) + fld('Arial-Bold', 0x20) + fld('Hexbound Legends', 0x40) + fld('Port by Arial-Bold on GitHub', 0x40) + \
      fld('Hex-terrain skirmish. Draft heroes and battle\nbots or friends over the network.', 0x80)
assert len(out) == 0x1960
open(os.path.join(HERE, '..', 'dist', 'opening.bnr'), 'wb').write(out)
small.resize((W * 6, H * 6), Image.NEAREST).save('/tmp/banner_6x.png')
print('dist/opening.bnr', len(out))
