#!/usr/bin/env python3
"""Make smallfont.c: 7-pixel-wide DejaVu Sans Mono (regular, bold), so that 79 columns fit the screen.
Usage: genmapfont.py > smallfont.c   Same glyph format as ../../../lib/genfont.py."""
from PIL import Image, ImageDraw, ImageFont
D = '/usr/share/fonts/truetype/dejavu/'
CHARS = list(range(32, 127)) + list(range(160, 256)) + [0x152, 0x153, 0x178, 0x2013, 0x2014, 0x2018, 0x2019, 0x201a,
    0x201c, 0x201d, 0x201e, 0x2022, 0x2026, 0x20ac, 0x2122, 0x2190, 0x2191, 0x2192, 0x2193]
print('/* Made by genmapfont.py from the DejaVu fonts (see lib/DejaVu-LICENSE.txt). Do not edit. */\n#include "k1text.h"')
fonts = [ImageFont.truetype(D + n + '.ttf', 12) for n in ('DejaVuSansMono', 'DejaVuSansMono-Bold')]
asc = max(f.getmetrics()[0] for f in fonts); height = asc + max(f.getmetrics()[1] for f in fonts)
rows = []
for s, f in enumerate(fonts):
    glyphs, bits = [], bytearray()
    for c in CHARS:
        im = Image.new('1', (80, 80)); d = ImageDraw.Draw(im); d.fontmode = '1'
        d.text((20, 20 + asc), chr(c), font=f, fill=1, anchor='ls')
        box = im.getbbox() or (20, 20, 20, 20)
        box = (box[0], max(box[1], 20), box[2], min(box[3], 20 + height)); w, h = box[2] - box[0], box[3] - box[1]
        glyphs.append('{%d,7,%d,%d,%d,%d}' % (len(bits), w, h, box[0] - 20, box[1] - 20))
        for y in range(h):
            v = 0
            for x in range(w): v |= (1 if im.getpixel((box[0] + x, box[1] + y)) else 0) << (7 - x % 8 + 8 * ((w - 1) // 8 - x // 8))
            bits += v.to_bytes((w + 7) // 8, 'big')
    print('static const struct glyph g%d[] = {%s};\nstatic const unsigned char b%d[] = {%s};' % (s, ','.join(glyphs), s, ','.join(map(str, bits))))
    rows.append('{%d,%d,7,g%d,b%d}' % (height, asc, s, s))
print('const struct font small_font[2] = {%s};' % ', '.join(rows))
