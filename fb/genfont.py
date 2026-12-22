#!/usr/bin/env python3
"""Make fonts.c: black-and-white DejaVu fonts for k1text.c.  Usage: genfont.py > fonts.c
Needs Pillow and the DejaVu fonts (Debian package fonts-dejavu)."""
import sys
from PIL import Image, ImageDraw, ImageFont
D = sys.argv[1] if len(sys.argv) > 1 else '/usr/share/fonts/truetype/dejavu/'
SIZES = [(18, 14, 8), (21, 17, 10), (25, 20, 12)]      # serif px, mono px, width of a mono cell
NAMES = ['DejaVuSerifCondensed', 'DejaVuSerifCondensed-Bold', 'DejaVuSerifCondensed-Italic',
         'DejaVuSerifCondensed-BoldItalic', 'DejaVuSansMono', 'DejaVuSansMono-Bold',
         'DejaVuSansMono-Oblique', 'DejaVuSansMono-BoldOblique']
EXTRA = [0x152, 0x153, 0x178, 0x2013, 0x2014, 0x2018, 0x2019, 0x201a, 0x201c, 0x201d, 0x201e,
         0x2022, 0x2026, 0x20ac, 0x2122, 0x2190, 0x2191, 0x2192, 0x2193]
CHARS = list(range(32, 127)) + list(range(160, 256)) + EXTRA
out = ['/* Made by genfont.py from the DejaVu fonts (see DejaVu-LICENSE.txt). Do not edit. */',
       '#include "k1text.h"', 'const unsigned short text_extra[] = { %s, 0 };' % ', '.join(map(hex, EXTRA))]
table = []
for n, (serif, mono, cell) in enumerate(SIZES):
    fonts = [ImageFont.truetype(D + f + '.ttf', mono if 'Mono' in f else serif) for f in NAMES]
    asc = max(f.getmetrics()[0] for f in fonts); height = asc + max(f.getmetrics()[1] for f in fonts)
    row = []
    for s, f in enumerate(fonts):
        glyphs, bits = [], bytearray()
        for c in CHARS:
            im = Image.new('1', (80, 80)); d = ImageDraw.Draw(im); d.fontmode = '1'
            d.text((20, 20 + asc), chr(c), font=f, fill=1, anchor='ls')
            box = im.getbbox() or (20, 20, 20, 20)
            # keep every glyph inside its line, so that lines never touch each other
            box = (box[0], max(box[1], 20), box[2], min(box[3], 20 + height))
            w, h = box[2] - box[0], box[3] - box[1]
            adv = cell if s >= 4 else max(1, round(f.getlength(chr(c))))
            glyphs.append('{%d,%d,%d,%d,%d,%d}' % (len(bits), adv, w, h, box[0] - 20, box[1] - 20))
            for y in range(h):
                v = 0
                for x in range(w): v |= (1 if im.getpixel((box[0] + x, box[1] + y)) else 0) << (7 - x % 8 + 8 * ((w - 1) // 8 - x // 8))
                bits += v.to_bytes((w + 7) // 8, 'big')
        assert len(bits) < 65536
        out.append('static const struct glyph g%d%d[] = {%s};' % (n, s, ','.join(glyphs)))
        out.append('static const unsigned char b%d%d[] = {%s};' % (n, s, ','.join(map(str, bits))))
        row.append('{%d,%d,%d,g%d%d,b%d%d}' % (height, asc, cell, n, s, n, s))
    table.append('{' + ',\n '.join(row) + '}')
    print('size %d: line height %d, cell %d' % (n, height, cell), file=sys.stderr)
out.append('const struct font text_fonts[%d][8] = {\n%s};' % (len(SIZES), ',\n'.join(table)))
print('\n'.join(out))
