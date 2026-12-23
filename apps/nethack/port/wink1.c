/* NetHack window port for the Kindle 1: screen, keys, menus.
 *
 * Screen, from the top: messages, map, status. NetHack's calls only change our copies of these;
 * nothing is drawn or sent to the e-ink until a key is needed and none is waiting. show() then
 * updates just the rectangle that changed.
 *
 * Ghosts decide the design: text drawn over other text is unreadable without a full refresh, so
 * messages fill their area downwards and the full refresh comes when it starts again at the top. */
#include "hack.h"
#include "dlb.h"
#include "func_tab.h"
#include "k1fb.h"
#include "k1key.h"
#include "k1text.h"
#include <ctype.h>
#include <sys/syscall.h>

extern const struct font small_font[2];
int k1_getpos;                      /* set by getpos(): keys move the map cursor */

#define LEFT 14                     /* text margin; the "new" arrow sits in it */
#define TEXT_W (FB_W - LEFT - 6)
#define PARTIALS 25                 /* fast updates before a cleaning one */
#define IDLE_MS (10 * 60 * 1000)    /* then save and leave, so that the Kindle can sleep */

/* our own keys, outside anything NetHack uses */
enum { K_BACK = 0x1000, K_ZOOM, K_CLEAN, K_PREV, K_NEXT, K_SYM, K_UP, K_DOWN, K_CLICK, K_IDLE, K_HUP };

static const struct font *F;        /* text: serif, eight styles */
static int LH;
static int dirty_all = 1, dirty_msg, dirty_stat, want_clean = 1;

/* ------------------------------------------------------------------ screen */

static unsigned char shown[FB_SIZE];
static int partials;

static void sim_text(void);

static void show(int clean)
{
    int x0 = FB_STRIDE, x1 = -1, y0 = -1, y1 = -1, x, y;

    for (y = 0; y < FB_H; y++) {
        unsigned char *a = fb + y * FB_STRIDE, *b = shown + y * FB_STRIDE;
        if (!memcmp(a, b, FB_STRIDE)) continue;
        if (y0 < 0) y0 = y;
        y1 = y;
        for (x = 0; a[x] == b[x]; x++) ;
        if (x < x0) x0 = x;
        for (x = FB_STRIDE - 1; a[x] == b[x]; x--) ;
        if (x > x1) x1 = x;
    }
    if (y0 < 0 && !clean) return;
    if (clean || ++partials > PARTIALS) {
        partials = 0;
        if (fb_update(1)) perror("full update");
    } else {
        /* some rows past the change, or the panel loses the last ones */
        y0 = y0 < 16 ? 0 : (y0 & ~7) - 8;
        y1 = (y1 & ~7) + 16;
        if (y1 > FB_H) y1 = FB_H;
        if (fb_update_rect(x0 * 4, y0, (x1 - x0 + 1) * 4, y1 - y0)) perror("partial update");
    }
    memcpy(shown, fb, FB_SIZE);
}

static int width(const char *s, int style) { return text_width(&F[style], s); }

/* Bytes of s that fit in w pixels, breaking at a space if there is one. */
static int fit(const char *s, int w)
{
    int i, x = 0, space = 0;

    for (i = 0; s[i]; i++) {
        x += text_char_width(&F[0], (uchar) s[i]);
        if (x > w) return space ? space : i ? i : 1;
        if (s[i] == ' ') space = i;
    }
    return i;
}

/* --------------------------------------------------------------------- map */

static struct { uchar ch, flags; short cmap; } map[ROWNO][COLNO];   /* cmap -1: not dungeon */
static uchar map_dirty[ROWNO][COLNO];
enum { M_BOLD = 1, M_PET = 2, M_BOULDER = 4 };

static const struct { int cw, ch; } zooms[] = { { 7, 16 }, { 10, 21 }, { 12, 24 } };
static int zoom = 1, cw, ch, cols, clipx = 1, mx, my;       /* clipx = first column shown */
static int curx, cury, boxx, boxy;  /* cursor as NetHack set it; box drawn round a cell, 0 = none */

static int mrows;                   /* message lines; one more is kept for "more" */
static int stat_y;

static void dirty_map(void) { memset(map_dirty, 1, sizeof map_dirty); }

static void use_zoom(int z)
{
    zoom = z;
    cw = zooms[z].cw; ch = zooms[z].ch;
    cols = min(FB_W / cw, COLNO - 1);
    mx = (FB_W - cols * cw) / 2;
    stat_y = FB_H - 8 - 3 * LH;
    my = stat_y - 6 - (ROWNO - 1) * ch;     /* row 0 is never used */
    mrows = (my - 6) / LH - 1;
}

static void look_at(int x)          /* scroll sideways so that column x is well inside */
{
    int c = clipx, margin = 7;

    if (cols >= COLNO - 1) c = 1;
    else if (x < clipx + margin || x >= clipx + cols - margin) c = x - cols / 2;
    if (c > COLNO - cols) c = COLNO - cols;
    if (c < 1) c = 1;
    if (c != clipx) { clipx = c; dirty_map(); want_clean = 1; }
}

static const struct font *map_font(int bold)
{
    return zoom ? &text_fonts[zoom][TEXT_FIXED | (bold ? TEXT_BOLD : 0)] : &small_font[bold];
}

static void draw_cell(int x, int y)
{
    enum { U = 1, D = 2, L = 4, R = 8 };
    static const uchar wall[] = { 0, U | D, L | R, D | R, D | L, U | R, U | L, U | D | L | R,
                                  U | L | R, D | L | R, U | D | L, U | D | R };
    int px = mx + (x - clipx) * cw, py = my + (y - 1) * ch, t = 2, i;
    int cx = px + (cw - t) / 2, cy = py + (ch - t) / 2, c = map[y][x].cmap, sym = map[y][x].ch;
    const struct font *f = map_font(map[y][x].flags & M_BOLD);

    fb_rect(px, py, cw, ch, WHITE);
    if (map[y][x].flags & M_BOULDER) {      /* a filled circle */
        int r = cw / 2 - (cw > 7), dy;
        for (dy = -r; dy <= r; dy++) {
            for (i = r; i * i + dy * dy > r * r + r / 2; i--) ;
            fb_rect(px + cw / 2 - i, py + ch / 2 + dy, 2 * i + 1, 1, BLACK);
        }
        return;
    }
    if (c > 0 && c < SIZE(wall)) {
        i = wall[c];
        if (i & U) fb_rect(cx, py, t, cy + t - py, BLACK);
        if (i & D) fb_rect(cx, cy, t, py + ch - cy, BLACK);
        if (i & L) fb_rect(px, cy, cx + t - px, t, BLACK);
        if (i & R) fb_rect(cx, cy, px + cw - cx, t, BLACK);
        return;
    }
    switch (c) {
    case S_vcdoor: case S_hcdoor:           /* closed door: an empty box */
        if (c == S_vcdoor) fb_rect(cx, py, t, ch, BLACK); else fb_rect(px, cy, cw, t, BLACK);
        fb_rect(px + 1, py + 3, cw - 2, ch - 6, BLACK);
        fb_rect(px + 3, py + 5, cw - 6, ch - 10, WHITE);
        return;
    case S_vodoor: fb_rect(px, cy - 1, cw, 4, BLACK); return;       /* open door: a thick bar */
    case S_hodoor: fb_rect(cx - 1, py + 1, 4, ch - 2, BLACK); return;
    case S_room: case S_darkroom: case S_ndoor:
        fb_rect(cx, cy, 2, 2, BLACK); return;
    case S_corr: case S_litcorr:
        fb_rect(px + cw / 2 - (cw + 2) / 4, py + ch / 2 - 3, (cw + 2) / 4 * 2, 6, BLACK); return;
    case S_bars:
        for (i = 1; i < cw; i += 3) fb_rect(px + i, py + 1, 1, ch - 2, BLACK);
        fb_rect(px, cy, cw, 2, BLACK);
        return;
    case S_pool: case S_water:              /* two waves */
        for (i = 0; i < cw; i++) {
            int h = (i * 4 / cw) & 1 ? 0 : 2;
            fb_rect(px + i, py + ch / 3 + h, 1, 2, BLACK);
            fb_rect(px + i, py + 2 * ch / 3 + h, 1, 2, BLACK);
        }
        return;
    case S_lava:                            /* white on black: do not step on it */
        fb_rect(px, py, cw, ch, BLACK);
        text_char(px, py + (ch - f->height) / 2, f, WHITE, '}');
        return;
    }
    if (sym > ' ') text_char(px, py + (ch - f->height) / 2, f, BLACK, sym);
    if (map[y][x].flags & M_PET) fb_rect(px + 1, py + ch - 2, cw - 2, 2, BLACK);
}

static void draw_box(int x, int y)
{
    int px = mx + (x - clipx) * cw - 2, py = my + (y - 1) * ch - 2, w = cw + 4, h = ch + 4;

    fb_rect(px, py, w, 2, BLACK); fb_rect(px, py + h - 2, w, 2, BLACK);
    fb_rect(px, py, 2, h, BLACK); fb_rect(px + w - 2, py, 2, h, BLACK);
}

static int on_map(int x, int y) { return x >= clipx && x < clipx + cols && y >= 1 && y < ROWNO; }

static void dirty_around(int x, int y)
{
    int i, j;
    for (j = max(1, y - 1); j <= min(ROWNO - 1, y + 1); j++)
        for (i = max(1, x - 1); i <= min(COLNO - 1, x + 1); i++) map_dirty[j][i] = 1;
}

static void draw_map(void)
{
    int x, y, bx = 0, by = 0;

    /* the cursor needs marking only where the player wouldn't expect it */
    if (curx > 0 && cury > 0 && (k1_getpos || curx != u.ux || cury != u.uy || map[cury][curx].ch != '@'))
        bx = curx, by = cury;
    if (!u.ux && !k1_getpos) bx = 0;
    if (bx != boxx || by != boxy) {
        if (boxx) dirty_around(boxx, boxy);
        boxx = bx; boxy = by;
    }
    if (boxx) dirty_around(boxx, boxy);
    for (y = 1; y < ROWNO; y++)
        for (x = clipx; x < clipx + cols; x++)
            if (map_dirty[y][x]) draw_cell(x, y);
    memset(map_dirty, 0, sizeof map_dirty);
    if (boxx && on_map(boxx, boxy)) draw_box(boxx, boxy);
}

/* ---------------------------------------------------------------- messages */

#define MAXROWS 24
#define LINE 200
#define HIST 200
static char ml[MAXROWS][LINE];
static int mn, unseen = -1, mark = -1;      /* rows used; first row not looked at yet; row of the arrow */
static char *hist[HIST];
static int hist_n;                          /* total ever added */

static int key(int ms);
static void render(void);

static void remember(const char *s)
{
    char **p = &hist[hist_n++ % HIST];
    if (*p) free(*p);
    *p = dupstr(s);
}

static void triangle(int x, int y, int h)   /* small arrow pointing right */
{
    int i;
    for (i = 0; 2 * i < h; i++) fb_rect(x + i, y + i, 1, h - 2 * i, BLACK);
}

static void draw_messages(void)
{
    int i;
    fb_rect(0, 0, FB_W, my - 4, WHITE);
    for (i = 0; i < mn; i++) text_draw(LEFT, 2 + i * LH, &F[0], BLACK, ml[i]);
    if (mark >= 0 && mark < mn) triangle(2, 2 + mark * LH + LH / 2 - 7, 15);
    fb_rect(0, my - 5, FB_W, 1, BLACK);
}

static void seen(void) { unseen = -1; }     /* the player has pressed a key */

static void wait_more(void)
{
    int k;
    const char *s = "Next page: more";

    if (unseen < 0 || program_state.done_hup) return;
    render();
    text_draw(FB_W - 8 - width(s, TEXT_BOLD), 2 + mrows * LH, &F[TEXT_BOLD], BLACK, s);
    for (;;) {
        show(want_clean); want_clean = 0;
        k = key(-1);
        if (k == K_CLEAN) want_clean = 1;
        else if (k == K_NEXT || k == K_CLICK || k == K_BACK || k == ' ' || k == '\n' || k == K_DOWN || k == K_HUP) break;
    }
    dirty_msg = 1;
    seen();
}

static void new_row(void)                   /* make room for one more line */
{
    if (mn >= mrows) {
        if (unseen == 0) wait_more();
        if (unseen > 0) { memmove(ml, ml + unseen, (mn - unseen) * sizeof ml[0]); mn -= unseen; unseen = 0; }
        else mn = 0;
        mark = -1;
        want_clean = 1;
    }
    if (unseen < 0) unseen = mn;
    if (mark < 0) mark = unseen;
    ml[mn++][0] = 0;
    dirty_msg = 1;
}

static void add_text(const char *s)         /* on new lines, wrapped */
{
    int n;
    do {
        new_row();
        n = fit(s, TEXT_W);
        if (n > LINE - 1) n = LINE - 1;
        sprintf(ml[mn - 1], "%.*s", n, s);
        for (s += n; *s == ' '; s++) ;
    } while (*s);
}

static void add_message(const char *s)
{
    if (!*s) return;
    remember(s);
    /* join short messages of the same turn */
    if (unseen >= 0 && mn > 0 && strlen(ml[mn - 1]) + strlen(s) + 3 < LINE
        && width(ml[mn - 1], 0) + width(s, 0) + 16 < TEXT_W) {
        strcat(ml[mn - 1], "  "); strcat(ml[mn - 1], s);
        dirty_msg = 1;
    } else
        add_text(s);
}

/* ------------------------------------------------------------------ status */

static char st[MAXBLSTATS][80];
static uchar st_on[MAXBLSTATS];
static long st_cond;

static const char *stv(int i) { return st_on[i] ? st[i] : ""; }

/* Every number has its own place, so that a change in one doesn't move (and ghost) the others. */
static void draw_status(void)
{
    static const struct { long mask; const char *name; } cond[] = {
        { BL_MASK_STONE, "Stone" }, { BL_MASK_SLIME, "Slime" }, { BL_MASK_STRNGL, "Strngl" },
        { BL_MASK_FOODPOIS, "FoodPois" }, { BL_MASK_TERMILL, "TermIll" }, { BL_MASK_BLIND, "Blind" },
        { BL_MASK_DEAF, "Deaf" }, { BL_MASK_STUN, "Stun" }, { BL_MASK_CONF, "Conf" },
        { BL_MASK_HALLU, "Hallu" }, { BL_MASK_LEV, "Lev" }, { BL_MASK_FLY, "Fly" }, { BL_MASK_RIDE, "Ride" } };
    char b[400];
    const char *g;
    int y = stat_y, i, x;

    fb_rect(0, y - 4, FB_W, FB_H - y + 4, WHITE);
    fb_rect(0, y - 4, FB_W, 1, BLACK);
    if (!st_on[BL_HP]) return;
    /* line 1: the figures to watch */
    sprintf(b, "HP %s(%s)", stv(BL_HP), stv(BL_HPMAX)); text_draw(6, y, &F[TEXT_BOLD], BLACK, b);
    sprintf(b, "Pw %s(%s)", stv(BL_ENE), stv(BL_ENEMAX)); text_draw(150, y, &F[0], BLACK, b);
    sprintf(b, "AC %s", stv(BL_AC)); text_draw(272, y, &F[0], BLACK, b);
    if (st_on[BL_HD]) sprintf(b, "HD %s", stv(BL_HD));
    else if (st_on[BL_EXP]) sprintf(b, "Xp %s/%s", stv(BL_XP), stv(BL_EXP));
    else sprintf(b, "Xp %s", stv(BL_XP));
    text_draw(346, y, &F[0], BLACK, b);
    g = index(stv(BL_GOLD), ':'); sprintf(b, "$ %s", g ? g + 1 : "0"); text_draw(486, y, &F[0], BLACK, b);
    y += LH;
    /* line 2: attributes and place */
    text_draw(6, y, &F[0], BLACK, stv(BL_LEVELDESC));
    for (i = BL_STR, x = 150; i <= BL_CH; i++, x += i == BL_DX ? 88 : 72) {
        static const char *const n[] = { "St", "Dx", "Co", "In", "Wi", "Ch" };
        sprintf(b, "%s %s", n[i - BL_STR], stv(i)); text_draw(x, y, &F[0], BLACK, b);
    }
    y += LH;
    /* line 3: name, then everything that is wrong */
    sprintf(b, "%s", stv(BL_TITLE));
    for (i = strlen(b); i && b[i - 1] == ' '; i--) b[i - 1] = 0;
    sprintf(eos(b), ", %s", stv(BL_ALIGN));
    if (st_on[BL_TIME]) sprintf(eos(b), "  T %s", stv(BL_TIME));
    text_draw(6, y, &F[0], BLACK, b);
    b[0] = 0;
    for (i = 0; i < SIZE(cond); i++) if (st_cond & cond[i].mask) sprintf(eos(b), "  %s", cond[i].name);
    if (*stv(BL_HUNGER) && strcmp(stv(BL_HUNGER), " ")) sprintf(eos(b), "  %s", stv(BL_HUNGER));
    if (*stv(BL_CAP) && strcmp(stv(BL_CAP), " ")) sprintf(eos(b), "  %s", stv(BL_CAP));
    x = FB_W - 8 - width(b, TEXT_BOLD);
    if (x < 0) x = 0;
    fb_rect(x, y, FB_W - x, LH, WHITE);
    text_draw(x, y, &F[TEXT_BOLD], BLACK, b);
}

/* Bring framebuffer memory up to date with everything above. */
static void render(void)
{
    if (dirty_all) {
        fb_clear(WHITE);
        dirty_map();
        dirty_msg = dirty_stat = 1; dirty_all = 0;
    }
    draw_map();                     /* the cursor box may reach over the lines, so map first */
    if (dirty_msg) draw_messages();
    if (dirty_stat) draw_status();
    dirty_msg = dirty_stat = 0;
}

/* -------------------------------------------------------------------- keys */

static const char sym_keys[] = "qwertyuiopasdfghjklzxcvbnm";
static const char sym_out[]  = "?!'\",;:-()&*+=#$%/_<>[]\\`^";

static int shift_char(int c)        /* what Shift plus a non-letter key gives */
{
    static const char in[] = "1234567890./@", out[] = "!@#$%^&*(),?\"";
    const char *p = c ? index(in, c) : 0;
    return p ? out[p - in] : toupper(c);
}

/* Wait for a key and translate it; 0 = time is up. Shift and Alt can be held, or tapped first. */
static int raw_key(int ms)
{
    static int shift, alt, used;    /* 0 up, 1 down, 2 tapped: applies to the next key */
    int e, c, s, a, left = ms;

    for (;;) {
        if (program_state.done_hup) return K_HUP;
        e = key_wait(ms < 0 ? 1000 : min(left, 1000));
        if (e < 0) {
            if (ms >= 0 && (left -= 1000) <= 0) return 0;
            continue;
        }
        c = e & 127;
        if (c == KEY_SHIFT || c == KEY_ALT) {
            int *m = c == KEY_SHIFT ? &shift : &alt;
            if (e < 128) { if (*m != 1) used = 0; *m = *m == 2 ? 0 : 1; }
            else if (*m == 1) *m = used ? 0 : 2;
            continue;
        }
        if (e >= 128) continue;
        s = shift; a = alt; used = 1;
        if (shift == 2) shift = 0;
        if (alt == 2) alt = 0;
        switch (c) {
        case KEY_ENTER: return '\n';
        case KEY_WHEEL_CLICK: return K_CLICK;
        case KEY_BKSP: return '\b';
        case KEY_BACK: case KEY_HOME: return K_BACK;
        case KEY_FONT: return a || s ? K_CLEAN : K_ZOOM;
        case KEY_SYM: return K_SYM;
        case KEY_PREV: return K_PREV;
        case KEY_NEXT_LEFT: case KEY_NEXT_RIGHT: return K_NEXT;
        case KEY_WHEEL_UP: return K_UP;
        case KEY_WHEEL_DOWN: return K_DOWN;
        }
        c = key_char(c);
        if (!c) { printf("key %d has no use here\n", e); continue; }
        if (a) c = isalpha(c) ? c == 'r' ? K_CLEAN : c & 31 : 0;        /* Alt is NetHack's Ctrl */
        else if (s) c = shift_char(c);
        if (c) return c;
    }
}

static int ask_symbol(void)
{
    static const char *const line[] = { "Q ?    W !    E '    R \"    T ,    Y ;    U :    I -    O (    P )",
        "A &    S *    D +    F =    G #    H $    J %    K /    L _", "Z <    X >    C [    V ]    B \\    N `    M ^" };
    static unsigned char under[FB_SIZE];
    const char *p;
    int k, i, h = 4 * LH + 10, y = FB_H - h;

    memcpy(under, fb, FB_SIZE);
    fb_rect(0, y, FB_W, h, WHITE);
    fb_rect(0, y, FB_W, 3, BLACK);
    text_draw(LEFT, y + 6, &F[TEXT_BOLD], BLACK, "Symbols: press the letter beside it");
    for (i = 0; i < 3; i++) text_draw(LEFT, y + 6 + (i + 1) * LH, &text_fonts[0][TEXT_FIXED], BLACK, line[i]);
    show(0);
    k = raw_key(-1);
    memcpy(fb, under, FB_SIZE);
    want_clean = 1;                 /* or the panel's ghost covers the status */
    p = k > 0 && k < 128 ? index(sym_keys, tolower(k)) : 0;
    return p ? sym_out[p - sym_keys] : 0;
}

/* The next key; symbols are resolved here, for any screen. */
static int key(int ms)
{
    int k;
    do {
        k = raw_key(ms);
        if (k != K_SYM) break;
        k = ask_symbol();
        if (!k) { show(1); want_clean = 0; }
    } while (!k);
    return k;
}

/* Show the game and wait for a key. Keys pressed during an update are dealt with before the next. */
static int game_key(int ms)
{
    int k;

    for (;;) {
        k = raw_key(0);
        if (k == K_SYM) { render(); show(want_clean); want_clean = 0; k = ask_symbol(); if (!k) continue; }
        if (!k) {
            render();
            sim_text();
            show(want_clean); want_clean = 0;
            k = key(ms);
            if (!k) return K_IDLE;
        }
        if (k == K_CLEAN) want_clean = 1;
        else if (k == K_ZOOM) {
            use_zoom((zoom + 1) % SIZE(zooms));
            if (mn > mrows) { memmove(ml, ml + mn - mrows, mrows * sizeof ml[0]); mn = mrows; }
            clipx = 1; look_at(k1_getpos ? curx : u.ux);
            dirty_all = want_clean = 1; mark = -1;
        } else {
            seen();
            return k;
        }
    }
}

/* ------------------------------------------------------- text and menu pages */

struct line { char *s; int attr; anything id; char ch, gch; boolean sel; long count; };
struct win { int type, n, cap; struct line *l; char *title; boolean menu; };
#define MAXWIN 30
static struct win *wins[MAXWIN];

static void win_free(struct win *w)
{
    while (w->n) free(w->l[--w->n].s);
    if (w->title) free(w->title), w->title = 0;
    w->menu = FALSE;
}

static struct line *win_line(struct win *w, int attr, const char *s)
{
    struct line *l;
    if (w->n == w->cap) {
        w->l = (struct line *) realloc(w->l, (w->cap = 2 * w->cap + 16) * sizeof *w->l);
        if (!w->l) panic("no memory");
    }
    l = &w->l[w->n++];
    memset(l, 0, sizeof *l);
    l->s = dupstr(s); l->attr = attr; l->count = -1;
    return l;
}

static int tabular(const char *s)           /* columns made with spaces need a fixed-width font */
{
    while (*s == ' ') s++;
    return strstr(s, "   ") != 0 || index(s, '|') != 0;
}

/* Show a page at a time. how = PICK_NONE, PICK_ONE, PICK_ANY. start = line of the arrow, or -1.
 * Returns -1 if cancelled, else 0; selections are left in the lines. */
static int run_page(struct win *w, int how, int start)
{
    int top = w->title && *w->title ? 1 : 0, per = (FB_H - 24) / LH - top - 1, page = 0, pages, cur = -1;
    int i, k, y, h, clean = 1, fixed = 0, r = 0, arrow = w->menu && how != PICK_NONE;
    long count = -1;
    char b[BUFSZ + 40];
    const struct font *table = 0;

    if (start != -2) for (i = 0; i < w->n; i++) if (tabular(w->l[i].s)) fixed = 1;
    if (fixed) {                    /* the largest fixed-width font that has room for every line */
        int most = 0;
        for (i = 0; i < w->n; i++) most = max(most, (int) strlen(w->l[i].s));
        most = (FB_W - LEFT - (w->menu ? 50 : 0)) / max(most, 1);
        table = most >= 10 ? &text_fonts[1][TEXT_FIXED] : most >= 8 ? &text_fonts[0][TEXT_FIXED] : small_font;
    }
    pages = (w->n + per - 1) / per;
    if (pages < 1) pages = 1;
    if (arrow) {
        for (i = 0; i < w->n && cur < 0; i++) if (w->l[i].id.a_void && w->l[i].sel && how == PICK_ONE) cur = i;
        if (start >= 0) cur = start;
        for (i = 0; i < w->n && cur < 0; i++) if (w->l[i].id.a_void) cur = i;
        if (cur >= 0) page = cur / per;
    }
    if (how == PICK_ONE) for (i = 0; i < w->n; i++) w->l[i].sel = FALSE;
    for (;;) {
        /* letters for lines that came without one start again on every page */
        char letters[] = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ", auto_ch[128];
        int first = page * per, last = min(first + per, w->n), nl = 0, own = 0;

        for (i = 0; i < w->n; i++) if (w->l[i].id.a_void && w->l[i].ch) own = 1;
        for (i = first; i < last; i++)
            auto_ch[i - first] = w->l[i].id.a_void ? own ? w->l[i].ch : nl < 52 ? letters[nl++] : 0 : 0;

        h = pages > 1 ? FB_H : (top + 1 + w->n) * LH + 20;
        fb_rect(0, 0, FB_W, h, WHITE);
        if (h < FB_H) fb_rect(0, h - 3, FB_W, 3, BLACK);
        y = 4;
        if (top) { text_draw(LEFT, y, &F[TEXT_BOLD], BLACK, w->title); y += LH; }
        for (i = first; i < last; i++, y += LH) {
            struct line *l = &w->l[i];
            int bold = l->attr != ATR_NONE || (w->menu && how != PICK_NONE && !l->id.a_void), x = LEFT;
            const struct font *f = fixed ? &table[bold] : &F[bold ? TEXT_BOLD : 0];
            if (w->menu && l->id.a_void) {
                if (i == cur) triangle(1, y + LH / 2 - 7, 15);
                if (l->sel) sprintf(b, l->count > 0 ? "%ld" : "+", l->count); else b[0] = 0;
                text_draw(x, y, &F[TEXT_BOLD], BLACK, b);
                if (auto_ch[i - first]) { sprintf(b, "%c", auto_ch[i - first]); text_draw(x + 24, y, &F[TEXT_BOLD], BLACK, b); }
                x += 50;
            }
            if (!fixed && x + text_width(f, l->s) > FB_W) f = &text_fonts[0][bold ? TEXT_BOLD : 0];
            text_draw(x, y + (LH - f->height) / 2, f, BLACK, l->s);
        }
        y = h - LH - 8;
        i = LEFT;
        if (count >= 0) sprintf(b, "Count: %ld", count);
        else if (how == PICK_ANY && w->menu) Strcpy(b, "Letter or click: mark    Enter: done    Back: cancel");
        else if (arrow) Strcpy(b, "Letter, or wheel and click    Back: cancel");
        else Strcpy(b, pages > 1 ? "Next / Previous page    Back: close" : "Any key: close");
        text_draw(i, y, &text_fonts[0][TEXT_ITALIC], BLACK, b);
        if (pages > 1) {
            sprintf(b, "%d of %d", page + 1, pages);
            text_draw(FB_W - 8 - width(b, TEXT_BOLD), y, &F[TEXT_BOLD], BLACK, b);
        }
#ifdef SIM
        for (i = first; i < last; i++) printf("PAGE %c%c %s\n", auto_ch[i - first] ? auto_ch[i - first] : ' ', w->l[i].sel ? '+' : ' ', w->l[i].s);
#endif
        /* wheel turns and letters typed during an update are drawn together */
        for (;;) {
            k = raw_key(0);
            if (!k) { show(clean); clean = 0; k = key(-1); }
            else if (k == K_SYM) { show(clean); clean = 0; k = ask_symbol(); }
            if (k) break;
        }
        if (k == K_CLEAN || k == K_ZOOM) { clean = 1; continue; }
        if (k == K_BACK || k == '\033' || k == K_HUP) { r = -1; break; }
        if (start == -2 && (k == K_PREV || k == K_UP)) { r = 1; break; }        /* the caller turns pages */
        if (start == -2 && (k == K_NEXT || k == K_DOWN)) { r = 2; break; }
        i = page;
        if (k == K_NEXT || k == ' ' || (k == '>' && w->menu)) {
            if (page + 1 < pages) page++;
            else if (!arrow) break;
            else page = 0;
        } else if (k == K_PREV || (k == '<' && w->menu)) { if (page) page--; }
        else if (k == K_DOWN || k == K_UP) {
            int d = k == K_DOWN ? 1 : -1, j;
            if (arrow) {
                for (j = cur + d; j >= 0 && j < w->n && !w->l[j].id.a_void; j += d) ;
                if (j >= 0 && j < w->n) { cur = j; page = cur / per; }
            } else if (page + d >= 0 && page + d < pages) page += d;
            else if (d > 0) break;
        } else if (!arrow) {
            if (pages == 1 || k == '\n' || k == K_CLICK) break;
        } else if (k == '\n' && how == PICK_ANY) break;
        else if (k == '\n' || k == K_CLICK) {
            if (cur < 0) break;
            w->l[cur].sel = how == PICK_ONE || !w->l[cur].sel;
            w->l[cur].count = count; count = -1;
            if (how == PICK_ONE) break;
        } else if (k >= '0' && k <= '9') {
            for (i = first; i < last && w->l[i].gch != k; i++) ;
            if (i == last || count >= 0) { count = max(count, 0) * 10 + k - '0'; if (count > 99999) count = -1; }
            i = page;
        } else if (k == '\b') count = -1;
        else if (how == PICK_ANY && k == '-') for (i = 0; i < w->n; i++) w->l[i].sel = FALSE;
        else if (how == PICK_ANY && k == '.') for (i = 0; i < w->n; i++) w->l[i].sel = w->l[i].id.a_void != 0;
        else if (k < 256) {
            int hit = -1, j;
            for (j = first; j < last && hit < 0; j++) if (auto_ch[j - first] == k) hit = j;
            if (own) for (j = 0; j < w->n && hit < 0; j++) if (w->l[j].id.a_void && w->l[j].ch == k) hit = j;
            for (j = 0; j < w->n && hit < 0; j++) if (w->l[j].id.a_void && w->l[j].gch == k) {
                if (how == PICK_ONE) hit = j;
                else { w->l[j].sel = !w->l[j].sel; w->l[j].count = -1; }
            }
            if (hit >= 0) {
                w->l[hit].sel = how == PICK_ONE || count > 0 || !w->l[hit].sel;
                w->l[hit].count = count; count = -1;
                if (how == PICK_ONE) break;
                cur = hit;
            }
        }
        if (page != first / per) {
            clean = 1;
            if (arrow && cur / per != page)
                for (cur = page * per; cur < w->n - 1 && !w->l[cur].id.a_void; cur++) ;
        }
    }
    dirty_all = want_clean = 1;
    seen();
    return r;
}

/* ------------------------------------------------------------ command menu */

static const char *pending_ext;     /* extended command chosen in the menu */
#define CTRL(c) ((c) & 31)

static const struct { int key; const char *ext, *what; } commands[] = {
    { 0, 0, "Often" },
    { 's', 0, "Search, or wait a turn" }, { ',', 0, "Pick up" }, { 'i', 0, "Inventory" },
    { ';', 0, "What is that? (point at the map)" }, { '_', 0, "Travel to a place" },
    { '>', 0, "Go down stairs" }, { '<', 0, "Go up stairs" }, { 'o', 0, "Open a door" }, { 'c', 0, "Close a door" },
    { CTRL('d'), 0, "Kick" }, { ':', 0, "Look at what is here" },
    { 0, 0, "Fight" },
    { 'F', 0, "Fight in a direction" }, { 'f', 0, "Fire" }, { 't', 0, "Throw" }, { 'Q', 0, "Choose what to fire" },
    { 'w', 0, "Wield a weapon" }, { 'x', 0, "Swap weapons" }, { 'Z', 0, "Cast a spell" }, { 'z', 0, "Zap a wand" },
    { '#', "pray", "Pray" },
    { 0, 0, "Use things" },
    { 'e', 0, "Eat" }, { 'q', 0, "Drink" }, { 'r', 0, "Read" }, { 'a', 0, "Apply a tool" },
    { 'W', 0, "Wear armour" }, { 'T', 0, "Take armour off" }, { 'P', 0, "Put on a ring or amulet" },
    { 'R', 0, "Remove a ring or amulet" }, { 'd', 0, "Drop" }, { 'D', 0, "Drop several" }, { 'E', 0, "Engrave" },
    { '#', "loot", "Open a box here" }, { '#', "force", "Force a lock" }, { '#', "dip", "Dip something" },
    { '#', "untrap", "Disarm a trap" }, { '#', "name", "Name things" },
    { 0, 0, "Other" },
    { 'p', 0, "Pay in a shop" }, { '#', "chat", "Talk" }, { '#', "offer", "Sacrifice" }, { '#', "ride", "Ride" },
    { '#', "enhance", "Improve skills" }, { CTRL('p'), 0, "Earlier messages" }, { CTRL('x'), 0, "About my character" },
    { CTRL('o'), 0, "Places visited" }, { '\\', 0, "Discoveries" }, { 'O', 0, "Options" }, { '?', 0, "Help" },
    { 'S', 0, "Save and leave" }, { '#', "quit", "Give up this game" } };

static int command_menu(void)
{
    static int last = -1;           /* start where the last choice was */
    struct win w;
    char b[80];
    int i, r = 0;

    memset(&w, 0, sizeof w);
    w.menu = TRUE;
    for (i = 0; i < SIZE(commands); i++) {
        struct line *l;
        if (!commands[i].key) { win_line(&w, ATR_BOLD, commands[i].what); continue; }
        if (commands[i].ext) sprintf(b, "%s  (#%s)", commands[i].what, commands[i].ext);
        else if (commands[i].key < 32) sprintf(b, "%s  (Alt + %c)", commands[i].what, commands[i].key + 64);
        else Strcpy(b, commands[i].what);
        l = win_line(&w, 0, b);
        l->id.a_int = i + 1;
        if (commands[i].key > 32 && !commands[i].ext) l->ch = commands[i].key;
    }
    if (run_page(&w, PICK_ONE, last) == 0)
        for (i = 0; i < w.n; i++) if (w.l[i].sel) {
            last = i;
            r = commands[i].key;
            pending_ext = commands[i].ext;
        }
    win_free(&w);
    free(w.l);
    return r;
}

void port_help(void)
{
    static const char *const help[] = {
        "Wheel or Enter: menu of commands", "Every command also has a letter; the menu shows it.", "",
        "H J K L: move left, down, up, right", "Y U B N: move diagonally", "Shift + those: run", "",
        "Next page: go on after a long message", "Previous page: earlier messages",
        "Back: leave a menu or question; else save and leave", "Aa: size of the map",
        "Alt + R: clean the screen", "Alt + letter: what other computers call Ctrl",
        "Sym: more symbols", "Shift + . / @: type , ? \"", "",
        "On the map:", "@ you,  letters: creatures,  underlined: your pet", "empty box: closed door,  thick bar: open door",
        "small square: corridor,  waves: water,  black: lava", "round ball: boulder", "",
        "After 10 minutes without a key the game saves and closes.", "Start NetHack again to go on." };
    struct win w;
    int i;
    memset(&w, 0, sizeof w);
    w.title = dupstr("NetHack on the Kindle");
    for (i = 0; i < SIZE(help); i++) win_line(&w, 0, help[i]);
    (void) run_page(&w, PICK_NONE, -1);
    win_free(&w);
    free(w.l);
}

/* -------------------------------------------------------- NetHack's window calls */

static void k1_init_nhwindows(int *argc, char **argv)
{
    (void) argc; (void) argv;
    F = text_fonts[1]; LH = F->height;
    if (fb_open() || key_open()) error("Can't use the screen or keyboard.");
    use_zoom(1);
    fb_clear(WHITE);
    iflags.window_inited = TRUE;
    iflags.menu_requested = FALSE;
}

static void k1_exit_nhwindows(const char *s)
{
    if (s && *s) add_message(s);
    if (iflags.window_inited && !program_state.done_hup) { render(); show(want_clean); want_clean = 0; }
    iflags.window_inited = FALSE;
    sync();                         /* the saved game reaches the flash */
}

static winid k1_create_nhwindow(int type)
{
    int i;
    for (i = 1; i < MAXWIN && wins[i]; i++) ;
    if (i == MAXWIN) panic("too many windows");
    wins[i] = (struct win *) alloc(sizeof *wins[i]);
    memset(wins[i], 0, sizeof *wins[i]);
    wins[i]->type = type;
    return i;
}

static struct win *get_win(winid i) { return i > 0 && i < MAXWIN ? wins[i] : 0; }

static void k1_print_glyph(winid i, XCHAR_P x, XCHAR_P y, int glyph, int bk)
{
    int c, color, flags = 0;
    unsigned special;

    (void) i; (void) bk;
    if (x < 1 || x >= COLNO || y < 0 || y >= ROWNO) return;
    (void) mapglyph(glyph, &c, &color, &special, x, y, 0);
    if (glyph_is_monster(glyph) || glyph_is_invisible(glyph) || glyph_is_warning(glyph)) flags |= M_BOLD;
    if (special & MG_PET) flags |= M_PET;
    if (glyph_is_object(glyph) && glyph_to_obj(glyph) == BOULDER) flags |= M_BOULDER;
    map[y][x].cmap = glyph_is_cmap(glyph) && !Is_rogue_level(&u.uz) ? glyph_to_cmap(glyph) : -1;
    map[y][x].ch = c; map[y][x].flags = flags;
    map_dirty[y][x] = 1;
}

static void k1_clear_nhwindow(winid i)
{
    struct win *w = get_win(i);
    if (!w) return;
    if (w->type == NHW_MAP) { memset(map, 0, sizeof map); dirty_map(); }
    else if (w->type == NHW_MENU || w->type == NHW_TEXT) win_free(w);
}

static void k1_display_nhwindow(winid i, BOOLEAN_P block)
{
    struct win *w = get_win(i);
    int j;

    if (!w) return;
    switch (w->type) {
    case NHW_MESSAGE:
        if (block && u.uhp != -1) wait_more();      /* -1: just saved, so simply close */
        break;
    case NHW_MAP:
        if (block) { if (unseen < 0) add_message("(Here is the map.)"); wait_more(); }
        break;
    case NHW_MENU: case NHW_TEXT:
        if (!w->n) break;
        /* a few lines, such as what lies here, are quicker to read among the messages */
        for (j = 0; j < w->n && !tabular(w->l[j].s); j++) ;
        if (w->n <= 6 && j == w->n && !program_state.gameover) {
            for (j = 0; j < w->n; j++) if (*w->l[j].s) { remember(w->l[j].s); add_text(w->l[j].s); }
        } else {
            wait_more();
            (void) run_page(w, PICK_NONE, -1);
        }
    }
}

static void k1_destroy_nhwindow(winid i)
{
    struct win *w = get_win(i);
    if (!w) return;
    win_free(w);
    if (w->l) free(w->l);
    free(w);
    wins[i] = 0;
}

static void k1_curs(winid i, int x, int y)
{
    struct win *w = get_win(i);
    if (w && w->type == NHW_MAP) curx = x, cury = y;
}

static void k1_putstr(winid i, int attr, const char *s)
{
    struct win *w = get_win(i);
    if (!w) return;
    if (w->type == NHW_MESSAGE) add_message(s);
    else if (w->type == NHW_MENU || w->type == NHW_TEXT) (void) win_line(w, attr, s);
}

static void k1_display_file(const char *name, BOOLEAN_P complain)
{
    dlb *f = dlb_fopen(name, "r");
    struct win w;
    char b[BUFSZ], t[2 * BUFSZ], *p, *q;

    if (!f) { if (complain) pline("Cannot open \"%s\".", name); return; }
    memset(&w, 0, sizeof w);
    while (dlb_fgets(b, sizeof b, f)) {
        for (p = b, q = t; *p && *p != '\n' && *p != '\r' && q < t + BUFSZ; p++)
            if (*p == '\t') do *q++ = ' '; while ((q - t) % 8);
            else *q++ = *p;
        *q = 0;
        (void) win_line(&w, 0, t);
    }
    (void) dlb_fclose(f);
    if (w.n) { wait_more(); (void) run_page(&w, PICK_NONE, -1); }
    win_free(&w);
    if (w.l) free(w.l);
}

static void k1_start_menu(winid i)
{
    struct win *w = get_win(i);
    if (w) { win_free(w); w->menu = TRUE; }
}

static void k1_add_menu(winid i, int glyph, const anything *id, CHAR_P c, CHAR_P g, int attr, const char *s, BOOLEAN_P sel)
{
    struct win *w = get_win(i);
    struct line *l;
    (void) glyph;
    if (!w) return;
    l = win_line(w, attr, s);
    l->id = *id; l->ch = c; l->gch = g; l->sel = sel;
}

static void k1_end_menu(winid i, const char *s)
{
    struct win *w = get_win(i);
    if (w && s) w->title = dupstr(s);
}

static int k1_select_menu(winid i, int how, menu_item **out)
{
    struct win *w = get_win(i);
    int j, n = 0;

    *out = 0;
    if (!w) return -1;
    wait_more();
    if (run_page(w, how, -1) < 0) return -1;
    if (how == PICK_NONE) return 0;
    for (j = 0; j < w->n; j++) n += w->l[j].sel && w->l[j].id.a_void;
    if (!n) return 0;
    *out = (menu_item *) alloc(n * sizeof **out);
    for (j = n = 0; j < w->n; j++) if (w->l[j].sel && w->l[j].id.a_void) {
        (*out)[n].item = w->l[j].id;
        (*out)[n++].count = w->l[j].count;
    }
    return n;
}

static void k1_nop(void) {}
static void k1_cliparound(int x, int y) { (void) y; look_at(x); }

static void k1_raw_print(const char *s)
{
    puts(s);
    if (iflags.window_inited) add_message(s);
}

static int k1_nhgetch(void)
{
    int k;
    do {
        k = game_key(-1);
        if (k == K_BACK || k == K_HUP) return '\033';
        if (k == K_CLICK || k == K_NEXT) return '\n';
    } while (k > 255);
    return k;
}

static int k1_nh_poskey(int *x, int *y, int *mod)
{
    int k, ms = IDLE_MS;

    (void) x; (void) y; (void) mod;
    if (k1_getpos) {                /* moving the map cursor */
        look_at(curx);
        for (;;) switch (k = game_key(-1)) {
        case K_BACK: case K_HUP: return '\033';
        case K_CLICK: case '\n': return '.';
        case K_DOWN: return 'm';    /* next creature, nearest first */
        case K_UP: return 'M';
        default: if (k < 256) return k;
        }
    }
#ifdef SIM
    if (getenv("NH_IDLE")) ms = atoi(getenv("NH_IDLE"));
#endif
    for (;;) {
        k = game_key(ms);
        mark = -1; dirty_msg = 1;
        switch (k) {
        case K_HUP: return '\033';
        case K_IDLE:
            if (multi || !program_state.something_worth_saving) break;
            add_message("Nobody is playing: the game is saved. Start NetHack again to go on.");
            if (dosave0()) {
                u.uhp = -1;
                exit_nhwindows((char *) 0);
                nh_terminate(EXIT_SUCCESS);
            }
            break;
        case K_BACK: return 'S';
        case K_PREV: return CTRL('p');
        case K_NEXT: case ' ': case '\b': break;
        case K_CLICK: case K_UP: case K_DOWN: case '\n':
            k = command_menu();
            if (k) return k;
            break;
        default: if (k < 256) return k;
        }
    }
}

static int k1_doprev_message(void)
{
    struct win w;
    int i;

    memset(&w, 0, sizeof w);
    for (i = max(0, hist_n - HIST); i < hist_n; i++) {
        const char *s = hist[i % HIST];
        char b[LINE];
        int n;
        do {
            n = min(fit(s, TEXT_W), LINE - 1);
            sprintf(b, "%.*s", n, s);
            (void) win_line(&w, 0, b);
            for (s += n; *s == ' '; s++) ;
        } while (*s);
    }
    /* newest page first: pad so that the last page is full, and start there */
    if (w.n) {
        int per = (FB_H - 24) / LH - 2, from = max(0, w.n - per);
        struct win p;
        for (;;) {
            char t[60];
            memset(&p, 0, sizeof p);
            sprintf(t, "Earlier messages%s", from ? "  (Previous page: older)" : "");
            p.title = dupstr(t);
            for (i = from; i < min(w.n, from + per); i++) (void) win_line(&p, 0, w.l[i].s);
            i = run_page(&p, PICK_NONE, -2);
            win_free(&p); free(p.l);
            if (i == 1 && from) from = max(0, from - per);
            else if (i == 2 && from + per < w.n) from = min(w.n - per, from + per);
            else break;
        }
    }
    win_free(&w);
    if (w.l) free(w.l);
    return 0;
}

/* Put text in the message area from row r on, replacing what was there: for typing. */
static void retype(int r, const char *s)
{
    mn = r;
    add_text(s);
}

/* Room for a question and its answer; returns the row it starts on. */
static int question_row(const char *q)
{
    if (mn + 5 > mrows) {
        if (unseen >= 0) wait_more();
        mn = 0; mark = -1; want_clean = 1;
    }
    unseen = mn;
    if (mark < 0) mark = mn;
    retype(mn, q);
    return unseen;
}

static char k1_yn_function(const char *q, const char *choices, CHAR_P def)
{
    char b[BUFSZ + 60], ch[40], *p;
    int k, row, esc;

    ch[0] = 0;
    if (choices) {
        (void) strncpy(ch, choices, sizeof ch - 1); ch[sizeof ch - 1] = 0;
        if ((p = index(ch, '\033')) != 0) *p = 0;       /* what follows is accepted but not shown */
        sprintf(b, "%.200s [%s]", q, ch);
    } else
        sprintf(b, "%.250s", q);
    row = question_row(b);
    esc = !choices ? '\033' : index(choices, 'q') ? 'q' : index(choices, 'n') ? 'n' : def;
    for (;;) {
        k = game_key(-1);
        if (mn > mrows || row >= mn) row = max(0, mn - 1);
        if (k == K_BACK || k == K_HUP || k == '\033') { k = esc; break; }
        if (!choices) {
            if ((k == K_CLICK || k == K_DOWN || k == K_UP) && strstri(q, "?*]")) k = '?';    /* list to choose from */
            if (k < 256) break;
            continue;
        }
        if (k == '\n' || k == ' ' || k == K_CLICK || k == K_NEXT) { k = def; break; }
        if (k > 255) continue;
        if (index(choices, '#') && isdigit(k)) {        /* how many */
            long n = 0;
            char t[BUFSZ + 100];
            do {
                if (k == '\b') n /= 10; else n = n * 10 + k - '0';
                if (n > 99999) n = 99999;
                sprintf(t, "%s %ld", b, n);
                retype(row, t);
                do k = game_key(-1); while (k != '\n' && k != K_CLICK && k != K_BACK && k != K_HUP && k != '\b' && !(k < 256 && isdigit(k)));
            } while (k < 256 && k != '\n');
            if (k == K_BACK || k == K_HUP) { k = esc; break; }
            yn_number = n;
            k = n ? '#' : 'n';
            break;
        }
        if (!index(choices, k)) k = tolower(k);
        if (index(choices, k)) break;
    }
    if (mn > 0 && k > ' ' && k < 127 && strlen(ml[mn - 1]) < LINE - 4) sprintf(eos(ml[mn - 1]), " %c", k), dirty_msg = 1;
    if (k > ' ' && k < 127) sprintf(eos(b), " %c", k);
    remember(b);
    seen();
    return k;
}

static void k1_getlin(const char *q, char *out)
{
    char b[2 * BUFSZ];
    int row = question_row(q), n = 0, k;

    out[0] = 0;
    for (;;) {
        k = game_key(-1);
        if (k == K_BACK || k == K_HUP) { Strcpy(out, "\033"); break; }
        if (k == '\n' || k == K_CLICK) break;
        if (k == '\b') { if (n) out[--n] = 0; }
        else if (k >= ' ' && k < 127 && n < 100) { out[n++] = k; out[n] = 0; }
        else continue;
        sprintf(b, "%.250s %s", q, out);
        if (row >= mrows) row = 0;
        retype(row, b);
    }
    sprintf(b, "%.250s %s", q, *out == '\033' ? "" : out);
    remember(b);
    seen();
}

static int k1_get_ext_cmd(void)
{
    char b[BUFSZ];
    int i, hit = -1, n = 0;

    if (pending_ext) { Strcpy(b, pending_ext); pending_ext = 0; }
    else getlin("Extended command: #", b);
    mungspaces(b);
    if (b[0] == '#') memmove(b, b + 1, strlen(b));
    if (!b[0] || b[0] == '\033') return -1;
    for (i = 0; extcmdlist[i].ef_txt; i++) {
        if (!strcmpi(b, extcmdlist[i].ef_txt)) return i;
        if ((extcmdlist[i].flags & AUTOCOMPLETE) && !(extcmdlist[i].flags & WIZMODECMD)
            && !strncmpi(b, extcmdlist[i].ef_txt, strlen(b))) hit = i, n++;
    }
    if (n == 1) return hit;
    pline(n ? "#%s could mean several commands." : "#%s: unknown extended command.", b);
    return -1;
}

static void k1_askname(void)
{
    do {
        getlin("What is your name?", plname);
        mungspaces(plname);
        plname[PL_NSIZ - 1] = 0;
        if (*plname == '\033') { exit_nhwindows((char *) 0); nh_terminate(EXIT_SUCCESS); }
    } while (!*plname);
}

/* One menu for each choice that is still open. */
static int choose(const char *title, int n, const char *(*name)(int), boolean (*ok)(int))
{
    winid win = create_nhwindow(NHW_MENU);
    menu_item *sel = 0;
    anything any;
    int i, r = ROLE_NONE, count = 0, only = 0;

    start_menu(win);
    for (i = 0; i < n; i++) if ((*ok)(i)) {
        any = zeroany; any.a_int = i + 1;
        add_menu(win, NO_GLYPH, &any, 'a' + count, 0, ATR_NONE, (*name)(i), MENU_UNSELECTED);
        count++; only = i;
    }
    if (count == 1) r = only;
    else {
        any = zeroany; any.a_int = 1000;
        add_menu(win, NO_GLYPH, &any, '*', 0, ATR_NONE, "Random", MENU_UNSELECTED);
        end_menu(win, title);
        if (select_menu(win, PICK_ONE, &sel) > 0) {
            r = sel[0].item.a_int == 1000 ? ROLE_RANDOM : sel[0].item.a_int - 1;
            free(sel);
        } else {
            destroy_nhwindow(win);
            clearlocks();
            exit_nhwindows((char *) 0);
            nh_terminate(EXIT_SUCCESS);
        }
    }
    destroy_nhwindow(win);
    return r;
}

static const char *role_name(int i)
{
    static char b[60];
    if (roles[i].name.f) sprintf(b, "%s / %s", roles[i].name.m, roles[i].name.f);
    else Strcpy(b, roles[i].name.m);
    return b;
}
static const char *race_name(int i) { return races[i].noun; }
static const char *gend_name(int i) { return genders[i].adj; }
static const char *align_name(int i) { return aligns[i].adj; }
static boolean role_ok(int i) { return ok_role(i, flags.initrace, flags.initgend, flags.initalign); }
static boolean race_ok(int i) { return ok_race(flags.initrole, i, flags.initgend, flags.initalign); }
static boolean gend_ok(int i) { return ok_gend(flags.initrole, flags.initrace, i, flags.initalign); }
static boolean align_ok(int i) { return ok_align(flags.initrole, flags.initrace, flags.initgend, i); }

static void k1_player_selection(void)
{
    int n;

    rigid_role_checks();
    for (n = 0; roles[n].name.m; n++) ;
    if (flags.initrole < 0) flags.initrole = choose("Who are you?", n, role_name, role_ok);
    if (flags.initrole == ROLE_RANDOM) {
        flags.initrole = pick_role(flags.initrace, flags.initgend, flags.initalign, PICK_RANDOM);
        if (flags.initrole < 0) flags.initrole = randrole(FALSE);
        flags.initrace = flags.initgend = flags.initalign = ROLE_RANDOM;
    }
    for (n = 0; races[n].noun; n++) ;
    if (flags.initrace == ROLE_NONE) flags.initrace = choose("What are you?", n, race_name, race_ok);
    if (flags.initrace < 0) flags.initrace = pick_race(flags.initrole, flags.initgend, flags.initalign, PICK_RANDOM);
    if (flags.initgend == ROLE_NONE) flags.initgend = choose("Male or female?", ROLE_GENDERS, gend_name, gend_ok);
    if (flags.initgend < 0) flags.initgend = pick_gend(flags.initrole, flags.initrace, flags.initalign, PICK_RANDOM);
    if (flags.initalign == ROLE_NONE) flags.initalign = choose("Your beliefs?", ROLE_ALIGNS, align_name, align_ok);
    if (flags.initalign < 0) flags.initalign = pick_align(flags.initrole, flags.initrace, flags.initgend, PICK_RANDOM);
}

static char *k1_getmsghistory(BOOLEAN_P init)
{
    static int i;
    if (init) i = max(0, hist_n - 40);
    return i < hist_n ? hist[i++ % HIST] : (char *) 0;
}

static void k1_putmsghistory(const char *s, BOOLEAN_P restoring)
{
    (void) restoring;
    if (s) remember(s);
}

static void k1_status_init(void) { WIN_STATUS = create_nhwindow(NHW_STATUS); }
static void k1_status_enablefield(int i, const char *nm, const char *fmt, BOOLEAN_P on) { (void) nm; (void) fmt; st_on[i] = on; }

static void k1_status_update(int i, genericptr_t p, int chg, int pc, int color, unsigned long *masks)
{
    (void) chg; (void) pc; (void) color; (void) masks;
    dirty_stat = 1;
    if (i == BL_CONDITION) st_cond = p ? *(long *) p : 0L;
    else if (i >= 0) { (void) strncpy(st[i], p ? (char *) p : "", sizeof st[i] - 1); }
}

static void k1_void_int(int x) { (void) x; }
static void k1_void_str(const char *s) { (void) s; }

struct window_procs k1_procs = {
    "k1", WC_HILITE_PET | WC_PLAYER_SELECTION, WC2_HILITE_STATUS | WC2_FLUSH_STATUS | WC2_SUPPRESS_HIST,
    { 1, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 1 },
    k1_init_nhwindows, k1_player_selection, k1_askname, k1_nop, k1_exit_nhwindows,
    k1_void_str, k1_nop, k1_create_nhwindow, k1_clear_nhwindow, k1_display_nhwindow, k1_destroy_nhwindow,
    k1_curs, k1_putstr, genl_putmixed, k1_display_file, k1_start_menu, k1_add_menu, k1_end_menu,
    k1_select_menu, genl_message_menu, k1_nop, k1_nop, k1_nop,
    k1_cliparound,
    k1_print_glyph, k1_raw_print, k1_raw_print, k1_nhgetch, k1_nh_poskey, k1_nop, k1_doprev_message,
    k1_yn_function, k1_getlin, k1_get_ext_cmd, k1_void_int, k1_nop,
    k1_nop, k1_nop, genl_outrip, genl_preference_update,
    k1_getmsghistory, k1_putmsghistory, k1_status_init, k1_nop, k1_status_enablefield, k1_status_update,
    genl_can_suspend_no,
};

/* Test builds also write each screen as text. */
static void sim_text(void)
{
#ifdef SIM
    int x, y, n;
    printf("SCREEN\n");
    for (y = 0; y < mn; y++) printf("MSG %s\n", ml[y]);
    for (y = 1; y < ROWNO; y++) {
        for (n = COLNO - 1; n > 0 && map[y][n].ch <= ' '; n--) ;
        printf("MAP ");
        for (x = 1; x <= n; x++) putchar(map[y][x].ch < ' ' ? ' ' : map[y][x].ch);
        putchar('\n');
    }
    printf("STAT %s hp=%s/%s ac=%s xl=%s %s hunger=%s cond=%lx at=%d,%d moves=%ld\n", stv(BL_TITLE), stv(BL_HP),
           stv(BL_HPMAX), stv(BL_AC), stv(BL_XP), stv(BL_LEVELDESC), stv(BL_HUNGER), st_cond, u.ux, u.uy, moves);
#endif
}
