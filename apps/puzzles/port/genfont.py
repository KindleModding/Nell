#!/usr/bin/env python3
"""Make cluefont.c: black-and-white DejaVu Sans in many sizes, for numbers in puzzles.
Usage: genfont.py > cluefont.c   Needs Pillow and the DejaVu fonts (Debian package fonts-dejavu)."""
import re, os
from PIL import Image, ImageDraw, ImageFont
D = '/usr/share/fonts/truetype/dejavu/'
SIZES = [9, 10, 11, 12, 13, 15, 17, 19, 21, 24, 27, 30, 34, 38, 43, 48, 54]
src = open(os.path.dirname(os.path.abspath(__file__)) + '/../../../lib/fonts.c').read()
extra = [int(x, 16) for x in re.search(r'text_extra\[\] = \{ (.*?), 0 \}', src)[1].split(', ')]
CHARS = list(range(32, 127)) + list(range(160, 256)) + extra
KEEP = set(range(32, 127)) | {0xb1, 0xd7, 0xf7}     # the rest is left empty: puzzles don't use it
print('/* Made by genfont.py from the DejaVu fonts (see lib/DejaVu-LICENSE.txt). Do not edit. */\n#include "gfx.h"')
rows = []
for n, px in enumerate(SIZES):
    row = []
    for b, name in enumerate(('DejaVuSans', 'DejaVuSans-Bold')):
        f = ImageFont.truetype(D + name + '.ttf', px); asc, desc = f.getmetrics(); glyphs, bits = [], bytearray()
        for c in CHARS:
            im = Image.new('1', (120, 120)); d = ImageDraw.Draw(im); d.fontmode = '1'
            if c in KEEP: d.text((30, 20 + asc), chr(c), font=f, fill=1, anchor='ls')
            box = im.getbbox() or (30, 20, 30, 20); w, h = box[2] - box[0], box[3] - box[1]
            glyphs.append('{%d,%d,%d,%d,%d,%d}' % (len(bits), round(f.getlength(chr(c))) if c in KEEP else 0, w, h, box[0] - 30, box[1] - 20))
            for y in range(h):
                line = bytearray((w + 7) // 8)
                for x in range(w):
                    if im.getpixel((box[0] + x, box[1] + y)): line[x // 8] |= 128 >> x % 8
                bits += line
        assert len(bits) < 65536
        print('static const struct glyph g%d_%d[] = {%s};' % (n, b, ','.join(glyphs)))
        print('static const unsigned char b%d_%d[] = {%s};' % (n, b, ','.join(map(str, bits))))
        row.append('{%d,%d,0,g%d_%d,b%d_%d}' % (asc + desc, asc, n, b, n, b))
    rows.append('{%d, {%s}}' % (px, ', '.join(row)))
print('const struct cluefont clue_fonts[] = {\n%s, {0}};' % ',\n'.join(rows))
