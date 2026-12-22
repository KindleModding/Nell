#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "vt.h"

struct vt vt;
static struct line *ring, alt[VT_ROWS];
static struct pen { int cx, cy, at, graph, g[2], origin; } pen, saved, main_pen;   /* cx, cy only used when stored */
static int rtop, rbot;                      /* scrolling region, both included */
static int wrapnext;                        /* the last column is filled: wrap before the next character */
static int insert, autowrap;
static unsigned char tabs[VT_COLS];
static enum { TEXT, ESC, CSI, STRING, STRING_ESC, CHARSET, SKIP } state;
static int par[16], npar, prefix, which;    /* the command being read */
static int uni, need, got; static unsigned char raw[4];     /* the UTF-8 character being read */

static struct line *at_line(long n) { return &ring[n % VT_KEEP]; }
static struct line *row(int y) { return vt.alt ? &alt[y] : at_line(vt.top + y); }
const struct line *vt_row(int y) { return row(y); }
const struct line *vt_line(long n) { return at_line(n); }

static void touch(int y) { if (vt.top + y < vt.touched) vt.touched = vt.top + y; }

static void blank(struct line *l, int from, int to)
{
    for (; from < to; from++) { l->c[from].ch = ' '; l->c[from].at = 0; }
}
static void blank_line(struct line *l) { blank(l, 0, VT_COLS); l->wrapped = 0; }

static int used(const struct line *l)
{
    int n = vt.cols;
    while (n && l->c[n - 1].ch == ' ' && !l->c[n - 1].at) n--;
    return n;
}

long vt_end(void)
{
    int y = vt.rows - 1;
    while (y > vt.cy && !used(row(y))) y--;
    return vt.top + y;
}

int vt_inverted(void)
{
    int x, y, n = 0;
    for (y = 0; y < vt.rows; y++)
        for (x = 0; x < vt.cols; x++) n += (row(y)->c[x].at & A_REV) != 0;
    return n > vt.rows * vt.cols * 3 / 4;
}

static void scroll_up(int from, int to, int n)
{
    int y;
    if (n > to - from + 1) n = to - from + 1;
    if (!vt.alt && !from && to == vt.rows - 1) {        /* these lines stay readable */
        for (; n > 0; n--) {
            vt.top++;
            if (vt.top + vt.rows - vt.first > VT_KEEP) vt.first = vt.top + vt.rows - VT_KEEP;
            blank_line(row(vt.rows - 1));
        }
        return;
    }
    for (y = from; y <= to; y++)
        if (y + n <= to) *row(y) = *row(y + n); else blank_line(row(y));
    touch(from);
}

static void scroll_down(int from, int to, int n)
{
    int y;
    if (n > to - from + 1) n = to - from + 1;
    for (y = to; y >= from; y--)
        if (y - n >= from) *row(y) = *row(y - n); else blank_line(row(y));
    touch(from);
}

static void move_to(int x, int y)
{
    vt.cx = x < 0 ? 0 : x >= vt.cols ? vt.cols - 1 : x;
    vt.cy = y < 0 ? 0 : y >= vt.rows ? vt.rows - 1 : y;
    wrapnext = 0;
    touch(vt.cy);
}

static void move_abs(int x, int y)          /* counted from the region in "origin" mode */
{
    if (pen.origin) { y += rtop; if (y < rtop) y = rtop; if (y > rbot) y = rbot; }
    move_to(x, y);
}

static void line_feed(void)
{
    if (vt.cy == rbot) scroll_up(rtop, rbot, 1);
    else if (vt.cy < vt.rows - 1) vt.cy++;
    wrapnext = 0;
}

static void reverse_feed(void)
{
    if (vt.cy == rtop) scroll_down(rtop, rbot, 1);
    else if (vt.cy) move_to(vt.cx, vt.cy - 1);
    wrapnext = 0;
}

static int graphic(int c)                   /* the VT100 line-drawing set, ` to ~ */
{
    static const unsigned short to[] = { '*', '#', ' ', ' ', ' ', ' ', 0xb0, 0xb1, ' ', ' ', 0x2518, 0x2510, 0x250c,
        0x2514, 0x253c, 0x2500, 0x2500, 0x2500, 0x2500, 0x2500, 0x251c, 0x2524, 0x2534, 0x252c, 0x2502, '<', '>', 'p', '#', 0xa3, 0xb7 };
    return c >= '`' && c <= '~' ? to[c - '`'] : c;
}

static void put(int c)
{
    struct line *l;
    if (pen.g[pen.graph]) c = graphic(c);
    if (wrapnext && autowrap) {
        row(vt.cy)->wrapped = 1;
        vt.cx = 0;
        line_feed();
    }
    l = row(vt.cy);
    if (insert && vt.cx < vt.cols - 1)
        memmove(&l->c[vt.cx + 1], &l->c[vt.cx], (vt.cols - vt.cx - 1) * sizeof(struct cell));
    l->c[vt.cx].ch = c > 0xffff ? 0xfffd : c;
    l->c[vt.cx].at = pen.at;
    if (vt.cx == vt.cols - 1) { l->wrapped = 0; wrapnext = 1; }
    else { vt.cx++; wrapnext = 0; }
}

static void store(struct pen *p) { *p = pen; p->cx = vt.cx; p->cy = vt.cy; }
static void recall(const struct pen *p) { pen = *p; move_to(p->cx, p->cy); }

static void second_screen(int on, int keep_cursor)
{
    int y;
    if (on == vt.alt) return;
    if (on) {
        store(&main_pen);
        vt.alt = 1;
        for (y = 0; y < VT_ROWS; y++) blank_line(&alt[y]);
    } else {
        vt.alt = 0;
        if (keep_cursor) move_to(vt.cx, vt.cy); else recall(&main_pen);
    }
    touch(0);
}

static void reset(void)
{
    int i;
    memset(&pen, 0, sizeof pen);
    saved = pen;
    rtop = 0; rbot = vt.rows - 1;
    insert = 0; autowrap = 1; wrapnext = 0;
    vt.appkeys = 0; vt.cursor = 1;
    for (i = 0; i < VT_COLS; i++) tabs[i] = i % 8 == 0;
}

static void erase(int x0, int y0, int x1, int y1)       /* from x0,y0 up to but not including x1,y1 */
{
    for (; y0 < y1; y0++, x0 = 0) { blank(row(y0), x0, vt.cols); row(y0)->wrapped = 0; touch(y0); }
    if (x0 < x1) { blank(row(y0), x0, x1); touch(y0); }
}

static int arg(int i, int dflt) { return i < npar && par[i] ? par[i] : dflt; }

static void mode(int on)
{
    int i;
    for (i = 0; i < npar; i++)
        if (prefix == '?') switch (par[i]) {
        case 1: vt.appkeys = on; break;
        case 6: pen.origin = on; move_abs(0, 0); break;
        case 7: autowrap = on; break;
        case 25: vt.cursor = on; break;
        case 47: case 1047: second_screen(on, 1); break;
        case 1049: second_screen(on, 0); break;
        } else if (par[i] == 4) insert = on;
}

static void style(void)
{
    int i, p;
    for (i = 0; i < npar; i++) {
        p = par[i];
        /* BusyBox vi "beeps" by drawing the screen inverted and, 0.1 s later, normally again. */
        if ((!p || p == 27) && (pen.at & A_REV) && vt_inverted()) vt.bell = 1;
        if (!p) pen.at = 0;
        else if (p == 1) pen.at |= A_BOLD;
        else if (p == 4) pen.at |= A_UNDER;
        else if (p == 7) pen.at |= A_REV;
        else if (p == 22) pen.at &= ~A_BOLD;
        else if (p == 24) pen.at &= ~A_UNDER;
        else if (p == 27) pen.at &= ~A_REV;
        else if (p == 38 || p == 48) i += i + 1 < npar && par[i + 1] == 5 ? 2 : 4;
        else if ((p > 40 && p < 48) || (p >= 100 && p < 108)) pen.at |= A_BACK;
        else if (p == 40 || p == 49) pen.at &= ~A_BACK;
    }
}

static void command(int c)
{
    struct line *l = row(vt.cy);
    int n = arg(0, 1), room = vt.cols - vt.cx, up, down;
    char s[32];

    if (prefix && prefix != '?') return;
    if (n > 9999) n = 9999;
    /* Moving up and down stops at the edge of the scrolling region, when it starts inside. */
    up = vt.cy >= rtop ? rtop : 0; down = vt.cy <= rbot ? rbot : vt.rows - 1;
    switch (c) {
    case 'A': move_to(vt.cx, vt.cy - n < up ? up : vt.cy - n); break;
    case 'B': case 'e': move_to(vt.cx, vt.cy + n > down ? down : vt.cy + n); break;
    case 'C': case 'a': move_to(vt.cx + n, vt.cy); break;
    case 'D': move_to(vt.cx - n, vt.cy); break;
    case 'E': move_to(0, vt.cy + n > down ? down : vt.cy + n); break;
    case 'F': move_to(0, vt.cy - n < up ? up : vt.cy - n); break;
    case 'G': case '`': move_to(n - 1, vt.cy); break;
    case 'H': case 'f': move_abs(arg(1, 1) - 1, n - 1); break;
    case 'd': move_abs(vt.cx, n - 1); break;
    case 'J':
        if (par[0] == 0) erase(vt.cx, vt.cy, 0, vt.rows);
        else if (par[0] == 1) erase(0, 0, vt.cx + 1, vt.cy);
        else if (par[0] == 2) erase(0, 0, 0, vt.rows);
        break;
    case 'K':
        if (par[0] == 0) { blank(l, vt.cx, vt.cols); l->wrapped = 0; }
        else if (par[0] == 1) blank(l, 0, vt.cx + 1);
        else if (par[0] == 2) { blank(l, 0, vt.cols); l->wrapped = 0; }
        break;
    case 'L': case 'M':
        if (vt.cy < rtop || vt.cy > rbot) break;
        if (c == 'L') scroll_down(vt.cy, rbot, n);
        else if (vt.cy || vt.alt || rbot != vt.rows - 1) scroll_up(vt.cy, rbot, n);
        else {                              /* deleting, not scrolling: nothing to keep */
            int y;
            for (y = 0; y < vt.rows; y++)
                if (y + n < vt.rows) *row(y) = *row(y + n); else blank_line(row(y));
            touch(0);
        }
        vt.cx = 0; wrapnext = 0;
        break;
    case '@':
        if (n > room) n = room;
        memmove(&l->c[vt.cx + n], &l->c[vt.cx], (room - n) * sizeof(struct cell));
        blank(l, vt.cx, vt.cx + n); wrapnext = 0;
        break;
    case 'P':
        if (n > room) n = room;
        memmove(&l->c[vt.cx], &l->c[vt.cx + n], (room - n) * sizeof(struct cell));
        blank(l, vt.cols - n, vt.cols); wrapnext = 0;
        break;
    case 'X': blank(l, vt.cx, vt.cx + (n > room ? room : n)); wrapnext = 0; break;
    case 'S': scroll_up(rtop, rbot, n); break;
    case 'T': scroll_down(rtop, rbot, n); break;
    case 'Z': while (n-- > 0 && vt.cx) do vt.cx--; while (vt.cx && !tabs[vt.cx]); wrapnext = 0; break;
    case 'g': if (par[0] == 3) memset(tabs, 0, sizeof tabs); else if (!par[0]) tabs[vt.cx] = 0; break;
    case 'h': mode(1); break;
    case 'l': mode(0); break;
    case 'm': if (!prefix) style(); break;
    case 'n':
        if (prefix) break;
        if (par[0] == 5) vt_reply("\033[0n");
        if (par[0] == 6) {
            sprintf(s, "\033[%d;%dR", vt.cy + 1 - (pen.origin ? rtop : 0), vt.cx + 1);
            vt_reply(s);
        }
        break;
    case 'c': if (!prefix && !par[0]) vt_reply("\033[?1;2c"); break;
    case 'r':
        if (prefix) break;
        up = arg(0, 1) - 1; down = arg(1, vt.rows) - 1;
        if (down >= vt.rows) down = vt.rows - 1;
        if (up >= down) break;
        rtop = up; rbot = down;
        move_abs(0, 0);
        break;
    case 's': if (!prefix) store(&saved); break;
    case 'u': if (!prefix) recall(&saved); break;
    }
}

static void escape(int c)
{
    state = TEXT;
    switch (c) {
    case '[': state = CSI; npar = 1; prefix = 0; memset(par, 0, sizeof par); break;
    case ']': case 'P': case 'X': case '^': case '_': state = STRING; break;
    case '(': case ')': state = CHARSET; which = c == ')'; break;
    case '*': case '+': case '#': case '%': case ' ': state = SKIP; break;
    case '7': store(&saved); break;
    case '8': recall(&saved); break;
    case 'D': line_feed(); break;
    case 'E': vt.cx = 0; line_feed(); break;
    case 'M': reverse_feed(); break;
    case 'H': tabs[vt.cx] = 1; break;
    case 'c': second_screen(0, 0); reset(); erase(0, 0, 0, vt.rows); move_to(0, 0); break;
    }
}

static void control(int c)
{
    switch (c) {
    case 7: vt.bell = 1; break;
    case 8: if (vt.cx) vt.cx--; wrapnext = 0; break;
    case 9: while (vt.cx < vt.cols - 1 && !tabs[++vt.cx]) ; break;
    case 10: case 11: case 12: line_feed(); break;
    case 13: vt.cx = 0; wrapnext = 0; break;
    case 14: pen.graph = 1; break;
    case 15: pen.graph = 0; break;
    case 24: case 26: state = TEXT; break;
    case 27: state = ESC; break;
    }
}

/* UTF-8; bytes that aren't valid UTF-8 are shown as Latin-1. */
static void text(int c)
{
    int i;
    if (need) {
        if ((c & 0xc0) == 0x80) {
            raw[got++] = c; uni = uni << 6 | (c & 0x3f);
            if (got <= need) return;
            need = 0;
            if (uni >= 0x300 && uni < 0x370) return;    /* accents that go on the letter before */
            if (uni >= 0xa0) put(uni);
            return;
        }
        need = 0;
        for (i = 0; i < got; i++) put(raw[i]);
        if (c < 32) return;                             /* a control character cut it off */
    }
    if (c < 0x80) put(c);
    else if (c >= 0xc2 && c < 0xf5) {
        need = c < 0xe0 ? 1 : c < 0xf0 ? 2 : 3;
        uni = c & (0x3f >> need); raw[0] = c; got = 1;
    } else if (c >= 0xa0) put(c);
}

void vt_put(const unsigned char *s, int n)
{
    int c;
    for (; n > 0; n--) {
        c = *s++;
        if (state == STRING || state == STRING_ESC) {   /* window titles and the like: ignored */
            if (c == 7 || c == 24 || c == 26 || (state == STRING_ESC && c == '\\')) state = TEXT;
            else state = c == 27 ? STRING_ESC : STRING;
            continue;
        }
        if (c < 32) {
            if (need) text(c);
            control(c);
            continue;
        }
        if (c == 127) continue;
        switch (state) {
        case ESC: escape(c); break;
        case SKIP: state = TEXT; break;
        case CHARSET: pen.g[which] = c == '0'; state = TEXT; break;
        case CSI:
            if (c >= '0' && c <= '9') { if (par[npar - 1] < 10000) par[npar - 1] = par[npar - 1] * 10 + c - '0'; }
            else if (c == ';' || c == ':') { if (npar < 16) npar++; else par[15] = 0; }
            else if (c >= 0x3c && c < 0x40) prefix = c;
            else if (c < 0x30) prefix = '!';            /* rare commands with an extra character */
            else { state = TEXT; if (c < 127) command(c); }
            break;
        default: text(c);
        }
    }
}

int vt_open(int cols, int rows)
{
    int y;
    if (!(ring = malloc(VT_KEEP * sizeof *ring))) return -1;
    vt.cols = cols; vt.rows = rows;
    for (y = 0; y < VT_KEEP; y++) blank_line(&ring[y]);
    reset();
    return 0;
}

/* Copy everything into a new ring, joining lines that were wrapped and wrapping them at the new width. */
void vt_resize(int cols, int rows)
{
    struct line *old = ring, *new_ring = malloc(VT_KEEP * sizeof *ring), *to;
    struct pen *mp = vt.alt ? &main_pen : 0;
    int was_alt = vt.alt, x, len, nc = 0, ncx = 0, y;
    long n, last, cur, out = 0, ncy = -1;

    if (!new_ring) return;
    if (!mp) { store(&main_pen); mp = &main_pen; }
    vt.alt = 0;
    for (y = vt.rows - 1; y > mp->cy && !used(at_line(vt.top + y)); y--) ;
    last = vt.top + y; cur = vt.top + mp->cy;
    to = new_ring; blank_line(to);
    for (n = vt.first; n <= last; n++) {
        struct line *l = &old[n % VT_KEEP];
        len = l->wrapped ? vt.cols : used(l);
        if (n == cur && len < mp->cx) len = mp->cx;     /* spaces before the cursor count */
        for (x = 0; x <= len; x++) {
            if (n == cur && x == mp->cx) {
                ncy = out; ncx = nc;
                if (nc == cols) { if (x < len) { ncy++; ncx = 0; } else ncx = cols - 1; }
            }
            if (x == len) break;
            if (nc == cols) { to->wrapped = 1; to = &new_ring[++out % VT_KEEP]; blank_line(to); nc = 0; }
            to->c[nc++] = l->c[x];
        }
        if (!l->wrapped && n < last) { to = &new_ring[++out % VT_KEEP]; blank_line(to); nc = 0; }
    }
    ring = new_ring; free(old);
    vt.cols = cols; vt.rows = rows;
    vt.top = out - rows + 1 > 0 ? out - rows + 1 : 0;
    if (ncy < vt.top) vt.top = ncy < 0 ? 0 : ncy;
    vt.first = out - VT_KEEP + 1 > 0 ? out - VT_KEEP + 1 : 0;
    if (vt.top + rows - vt.first > VT_KEEP) vt.first = vt.top + rows - VT_KEEP;
    for (n = out + 1; n < vt.top + rows; n++) blank_line(at_line(n));
    mp->cx = ncx; mp->cy = ncy - vt.top;
    rtop = 0; rbot = rows - 1; wrapnext = 0; vt.touched = vt.top;
    if (saved.cx >= cols) saved.cx = cols - 1;
    if (saved.cy >= rows) saved.cy = rows - 1;
    vt.alt = was_alt;
    if (was_alt) move_to(vt.cx, vt.cy); else { vt.cx = mp->cx; vt.cy = mp->cy; }
}
