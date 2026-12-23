#include <stdlib.h>
#include <string.h>
#include "gfx.h"

struct blitter { int w, h, x, y; unsigned char *p; };
#ifndef BLITTER_FROMSAVED
#define BLITTER_FROMSAVED (-1)
#endif
enum { INK_BLACK = 254, INK_WHITE = 255 };
static unsigned char canvas[CANVAS_H][CANVAS_W];
static int cx0, cy0, cx1 = CANVAS_W, cy1 = CANVAS_H;    /* clipping */
static unsigned char fill[256][8];                      /* 8x8 pattern of each colour */
static char text_ink[256], line_ink[256];
char status_text[200];

static const struct { char c; unsigned char p[8]; } patterns[] = {
    { '.', { 0 } },
    { 'l', { 0x88, 0, 0, 0, 0x22, 0, 0, 0 } },
    { 'm', { 0x88, 0, 0x22, 0, 0x88, 0, 0x22, 0 } },
    { 'c', { 0xcc, 0xcc, 0x33, 0x33, 0xcc, 0xcc, 0x33, 0x33 } },
    { 'd', { 0x77, 0xff, 0xdd, 0xff, 0x77, 0xff, 0xdd, 0xff } },
    { '#', { 255, 255, 255, 255, 255, 255, 255, 255 } },
    { '/', { 0x03, 0x06, 0x0c, 0x18, 0x30, 0x60, 0xc0, 0x81 } },
    { '\\', { 0xc0, 0x60, 0x30, 0x18, 0x0c, 0x06, 0x03, 0x81 } },
    { '-', { 0xff, 0xff, 0, 0, 0, 0, 0, 0 } },
    { '|', { 0xc0, 0xc0, 0xc0, 0xc0, 0xc0, 0xc0, 0xc0, 0xc0 } },
    { '+', { 0xff, 0xff, 0xc0, 0xc0, 0xc0, 0xc0, 0xc0, 0xc0 } },
    { 'x', { 0xc3, 0x66, 0x3c, 0x18, 0x18, 0x3c, 0x66, 0xc3 } },
    { 'o', { 0, 0x18, 0x3c, 0x7e, 0x7e, 0x3c, 0x18, 0 } },
};

static void set_fill(int i, char c)
{
    unsigned k;
    for (k = 0; k < sizeof patterns / sizeof *patterns; k++)
        if (patterns[k].c == c) memcpy(fill[i], patterns[k].p, 8);
}

void set_colours(const float *rgb, int n, const char *inks)
{
    int i;

    memset(fill[INK_BLACK], 255, 8);
    memset(fill[INK_WHITE], 0, 8);
    for (i = 0; i < n && i < INK_BLACK; i++) {
        const float *c = rgb + 3 * i;
        float light = .3F * c[0] + .59F * c[1] + .11F * c[2];
        set_fill(i, light > .62F ? '.' : light > .3F ? 'm' : '#');
        text_ink[i] = c[0] > .8F && c[1] < .5F && c[2] < .5F ? 'e' : light > .9F ? 'w' : 'r';
        line_ink[i] = light > .85F ? 'w' : 'b';
    }
    while (inks && *inks) {
        int last = i = strtol(inks, (char **)&inks, 10);
        if (inks[0] == '-') last = strtol(inks + 1, (char **)&inks, 10);
        if (inks[0] != '=') break;
        for (; i <= last && i < INK_BLACK; i++) {
            if (inks[1] != '_') set_fill(i, inks[1]);
            if (inks[2] != '_') text_ink[i] = inks[2];
            if (inks[3] != '_') line_ink[i] = inks[3];
        }
        inks += 4;
        while (*inks == ' ') inks++;
    }
}

void clear_canvas(void)
{
    memset(canvas, INK_WHITE, sizeof canvas);
    cx0 = cy0 = 0; cx1 = CANVAS_W; cy1 = CANVAS_H;
}

void show_canvas(int x0, int y0, int w, int h)
{
    int x, y;

    for (y = 0; y < h; y++) {
        const unsigned char *s = canvas[y];
        for (x = 0; x < w; x++) {
            int X = x0 + x, Y = y0 + y;
            unsigned char *p = fb + Y * FB_STRIDE + (X >> 2);
            int shift = 6 - 2 * (X & 3), black = fill[s[x]][y & 7] << (x & 7) & 128;
            *p = (*p & ~(3 << shift)) | (black ? 3 << shift : 0);
        }
    }
}

static void dot(int x, int y, int v)
{
    if (x >= cx0 && x < cx1 && y >= cy0 && y < cy1) canvas[y][x] = v;
}

static void line_dot(int x, int y, int colour, int along)
{
    char l = line_ink[colour];
    if (l == 'B') { dot(x, y, INK_BLACK); dot(x + 1, y, INK_BLACK); dot(x - 1, y, INK_BLACK); }
    else if (l != 'd') dot(x, y, l == 'w' ? INK_WHITE : INK_BLACK);
    else dot(x, y, along & 2 ? INK_BLACK : INK_WHITE);
}

static void d_rect(drawing *dr, int x, int y, int w, int h, int colour)
{
    int i, j;

    if (w <= 2 || h <= 2) {             /* a line, really */
        for (j = 0; j < h; j++) for (i = 0; i < w; i++) line_dot(x + i, y + j, colour, w > h ? x + i : y + j);
        return;
    }
    if (x < cx0) { w -= cx0 - x; x = cx0; }
    if (y < cy0) { h -= cy0 - y; y = cy0; }
    if (x + w > cx1) w = cx1 - x;
    if (y + h > cy1) h = cy1 - y;
    if (w > 0) for (j = 0; j < h; j++) memset(&canvas[y + j][x], colour, w);
}

static void d_line(drawing *dr, int x1, int y1, int x2, int y2, int colour)
{
    int dx = abs(x2 - x1), dy = abs(y2 - y1), sx = x1 < x2 ? 1 : -1, sy = y1 < y2 ? 1 : -1, e = dx - dy, n;

    for (n = 0; n <= 4000; n++) {
        int e2 = 2 * e;
        line_dot(x1, y1, colour, dx > dy ? x1 : y1);
        if (x1 == x2 && y1 == y2) break;
        if (e2 > -dy) { e -= dy; x1 += sx; }
        if (e2 < dx) { e += dx; y1 += sy; }
    }
}

static void d_polygon(drawing *dr, const int *c, int n, int fillcolour, int outline)
{
    int y, i, k, m, lo = c[1], hi = c[1], xs[64];

    for (i = 1; i < n; i++) { if (c[2 * i + 1] < lo) lo = c[2 * i + 1]; if (c[2 * i + 1] > hi) hi = c[2 * i + 1]; }
    if (lo < cy0) lo = cy0;
    if (hi >= cy1) hi = cy1 - 1;
    if (fillcolour >= 0) for (y = lo; y <= hi; y++) {
        for (i = m = 0; i < n; i++) {
            int xa = c[2 * i], ya = c[2 * i + 1], xb = c[2 * ((i + 1) % n)], yb = c[2 * ((i + 1) % n) + 1], x;
            if ((ya <= y) == (yb <= y) || m == 64) continue;
            x = xa + (int)((long long)(y - ya) * (xb - xa) / (yb - ya));
            for (k = m++; k > 0 && xs[k - 1] > x; k--) xs[k] = xs[k - 1];
            xs[k] = x;
        }
        for (i = 0; i + 1 < m; i += 2) for (k = xs[i] < 0 ? 0 : xs[i]; k <= xs[i + 1] && k < cx1; k++) dot(k, y, fillcolour);
    }
    if (outline >= 0) for (i = 0; i < n; i++)
        d_line(dr, c[2 * i], c[2 * i + 1], c[2 * ((i + 1) % n)], c[2 * ((i + 1) % n) + 1], outline);
}

static void d_circle(drawing *dr, int cx, int cy, int r, int fillcolour, int outline)
{
    int x, y, d;

    for (y = -r; y <= r; y++) for (x = -r; x <= r; x++) {
        d = 4 * (x * x + y * y);
        if (d > (2 * r + 1) * (2 * r + 1)) continue;
        if (r && d > (fillcolour < 0 /* a ring alone marks a choice: bold */ && r > 6 ? (2 * r - 6) * (2 * r - 6) : (2 * r - 1) * (2 * r - 1))) {
            if (outline >= 0) line_dot(cx + x, cy + y, outline, x + y);
        } else if (fillcolour >= 0) dot(cx + x, cy + y, fillcolour);
    }
}

static int next_char(const char **s)            /* UTF-8, as far as the fonts go */
{
    int c = (unsigned char)*(*s)++;
    if (c < 0xc0) return c;
    if (c < 0xe0) { c = (c & 31) << 6 | (**s & 63); if (**s) ++*s; return c; }
    c = (c & 15) << 12 | ((*s)[0] & 63) << 6 | ((*s)[1] & 63);
    *s += 2;
    return c;
}

static void d_text(drawing *dr, int x, int y, int fonttype, int size, int align, int colour, const char *text)
{
    const struct cluefont *k = clue_fonts;
    const struct font *f;
    const char *s;
    char ink = text_ink[colour];
    int w = 0, i, j, c, v = ink == 'w' || ink == 'e' ? INK_WHITE : INK_BLACK;

    while (k[1].px && k[1].px <= size) k++;
    f = &k->f[ink != 'r' && ink != 'g'];
    for (s = text; *s; ) w += text_char_width(f, next_char(&s));
    if (align & ALIGN_HCENTRE) x -= w / 2;
    else if (align & ALIGN_HRIGHT) x -= w;
    if (align & ALIGN_VCENTRE) y += (k->px * 73 / 100 + 1) / 2;         /* now the baseline */
    if (ink == 'e' || ink == 'k')
        for (j = y - k->px * 73 / 100 - 2; j < y + 3; j++) for (i = x - 2; i < x + w + 2; i++) dot(i, j, ink == 'e' ? INK_BLACK : INK_WHITE);
    y -= f->ascent;
    for (s = text; *s; ) {
        const struct glyph *g;
        const unsigned char *p;
        c = next_char(&s);
        g = text_glyph(f, c);
        for (p = f->bits + g->off, j = 0; j < g->h; j++, p += (g->w + 7) / 8)
            for (i = 0; i < g->w; i++)
                if (p[i >> 3] << (i & 7) & 128 && (ink != 'g' || (x + g->x + i + y + g->y + j) & 1))
                    dot(x + g->x + i, y + g->y + j, v);
        x += g->adv;
    }
}

static char *d_fallback(drawing *dr, const char *const *strings, int n)
{
    int i;
    for (i = 0; i < n; i++) {
        const char *s = strings[i];
        int ok = 1, c;
        while (*s) { c = next_char(&s); if (!((c >= 32 && c < 127) || c == 0xd7 || c == 0xf7)) ok = 0; }
        if (ok) return dupstr(strings[i]);
    }
    return dupstr(strings[n - 1]);
}

static void d_clip(drawing *dr, int x, int y, int w, int h)
{
    cx0 = x < 0 ? 0 : x; cy0 = y < 0 ? 0 : y;
    cx1 = x + w > CANVAS_W ? CANVAS_W : x + w; cy1 = y + h > CANVAS_H ? CANVAS_H : y + h;
}
static void d_unclip(drawing *dr) { cx0 = cy0 = 0; cx1 = CANVAS_W; cy1 = CANVAS_H; }
static void d_none(drawing *dr) {}
static void d_update(drawing *dr, int x, int y, int w, int h) {}
static void d_status(drawing *dr, const char *text)
{
    strncpy(status_text, text, sizeof status_text - 1);
}

static blitter *b_new(drawing *dr, int w, int h)
{
    blitter *b = snew(blitter);
    b->w = w; b->h = h; b->p = snewn(w * h, unsigned char);
    return b;
}
static void b_free(drawing *dr, blitter *b) { sfree(b->p); sfree(b); }
static void b_copy(blitter *b, int save)
{
    int i, j;
    for (j = 0; j < b->h; j++) for (i = 0; i < b->w; i++) {
        int x = b->x + i, y = b->y + j;
        if (x < 0 || y < 0 || x >= CANVAS_W || y >= CANVAS_H) continue;
        if (save) b->p[j * b->w + i] = canvas[y][x]; else canvas[y][x] = b->p[j * b->w + i];
    }
}
static void b_save(drawing *dr, blitter *b, int x, int y) { b->x = x; b->y = y; b_copy(b, 1); }
static void b_load(drawing *dr, blitter *b, int x, int y)
{
    if (x != BLITTER_FROMSAVED && y != BLITTER_FROMSAVED) { b->x = x; b->y = y; }
    b_copy(b, 0);
}

const drawing_api k1_drawing = {
    1, d_text, d_rect, d_line, d_polygon, d_circle, d_update, d_clip, d_unclip, d_none, d_none, d_status,
    b_new, b_free, b_save, b_load, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, d_fallback, NULL
};
