#include "k1text.h"

static int find(int c)
{
    int i;

    if (c >= 32 && c < 127) return c - 32;
    if (c >= 160 && c < 256) return c - 160 + 95;
    for (i = 0; text_extra[i]; i++)
        if (text_extra[i] == c) return i + 95 + 96;
    return -1;
}

const struct glyph *text_glyph(const struct font *f, int c)
{
    int i = find(c);
    return f->g + (i < 0 ? '?' - 32 : i);
}

int text_has(int c) { return find(c) >= 0; }
int text_char_width(const struct font *f, int c) { return text_glyph(f, c)->adv; }

int text_width(const struct font *f, const char *s)
{
    int w = 0;
    while (*s) w += text_char_width(f, (unsigned char)*s++);
    return w;
}

int text_char(int x, int y, const struct font *f, int color, int c)
{
    const struct glyph *g = text_glyph(f, c);
    const unsigned char *p = f->bits + g->off;
    int row, col;

    for (row = 0; row < g->h; row++, p += (g->w + 7) / 8)
        for (col = 0; col < g->w; col++)
            if (p[col >> 3] << (col & 7) & 128)
                fb_pixel(x + g->x + col, y + g->y + row, color);
    return x + g->adv;
}

int text_draw(int x, int y, const struct font *f, int color, const char *s)
{
    while (*s) x = text_char(x, y, f, color, (unsigned char)*s++);
    return x;
}
