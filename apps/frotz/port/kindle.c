/* Frotz on the Kindle 1: screen, keyboard, files and the game list.
 *
 * The Z-machine core (../src/common) draws through the os_* functions here into the framebuffer
 * memory. Nothing reaches the e-ink until show(), which is called only when we are about to wait
 * for a key, compares memory with what the screen last showed, and updates just that part. */
#include <ctype.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>
#include "frotz.h"
#include "k1dir.h"
#include "k1fb.h"
#include "k1key.h"
#include "k1text.h"

extern f_setup_t f_setup;
extern z_header_t z_header;
extern bool read_yes_or_no(const char *);

/* our own keys, outside anything a Z-machine character can be */
enum { K_BACK = 0x10000, K_REFRESH, K_PREV, K_NEXT, K_SYM, K_HELP, K_DEL_LINE };

static struct { int size; char last[80]; } cfg = { 1, "" };

static const struct font *F;        /* the eight styles of the chosen size */
static int LH, CW;                  /* line height, width of a fixed cell */
static int ox, oy, sw, sh;          /* text area: whole cells, centered on the screen */

static int cx, cy;                  /* cursor, 0-based, in the text area */
static int zfont = TEXT_FONT, zstyle;
static int from_menu, unsaved_file;
static long story_base, story_len;
static char *self;

/* ------------------------------------------------------------------ screen */

static unsigned char shown[FB_SIZE], under[FB_SIZE];
static int first_show = 1;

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
    if ((y1 - y0) * 3 > FB_H) clean = 1;        /* new page of text: the fast update ghosts too much */
    if (first_show || clean) {
        first_show = 0;
        if (fb_update(1)) perror("full update");
    } else {
        /* On the device, letters lost their lowest rows when the area ended right below them. */
        y0 = y0 < 16 ? 0 : (y0 & ~7) - 8;
        y1 = (y1 & ~7) + 16;
        if (y1 > FB_H) y1 = FB_H;
        if (fb_update_rect(x0 * 4, y0, (x1 - x0 + 1) * 4, y1 - y0)) perror("partial update");
    }
    memcpy(shown, fb, FB_SIZE);
}

static const struct font *font_for(int font, int style)
{
    int i = 0;
    if (style & BOLDFACE_STYLE) i |= TEXT_BOLD;
    if (style & EMPHASIS_STYLE) i |= TEXT_ITALIC;
    if ((style & FIXED_WIDTH_STYLE) || font == FIXED_WIDTH_FONT) i |= TEXT_FIXED;
    return &F[i];
}

static void use_size(int size)
{
    cfg.size = size;
    F = text_fonts[size];
    LH = F->height;
    CW = F->cell;
    sw = (FB_W - 20) / CW * CW; ox = (FB_W - sw) / 2;
    sh = (FB_H - 16) / LH * LH; oy = (FB_H - sh) / 2;
}

/* ------------------------------------------------------------- scroll-back */

#define HIST 600                    /* lines */
static unsigned char *hist;
static int hist_n, hist_next, hist_top;

static void hist_add(int y)
{
    if (!hist && !(hist = malloc(HIST * LH * FB_STRIDE))) return;
    if (!hist_n) {                  /* skip the empty lines before the first text */
        int i;
        for (i = 0; i < LH * FB_STRIDE && !fb[y * FB_STRIDE + i]; i++) ;
        if (i == LH * FB_STRIDE) return;
    }
    memcpy(hist + hist_next * LH * FB_STRIDE, fb + y * FB_STRIDE, LH * FB_STRIDE);
    hist_next = (hist_next + 1) % HIST;
    if (hist_n < HIST) hist_n++;
}

static int raw_key(int ms);

static void bar(int y, const char *s)               /* white on black, whole width */
{
    fb_rect(0, y, FB_W, LH + 2, BLACK);
    text_draw(ox, y + 1, &F[0], WHITE, s);
}

/* Look at text that scrolled away. Returns the key that ended it, 0 for "back at the end". */
static int scrollback(void)
{
    int top = hist_top, rows = (oy + sh - top) / LH, back = 0, step = rows - 2, i, k;

    if (!hist_n) return 0;
    memcpy(under, fb, FB_SIZE);
    do {
        back += step;
        if (back > hist_n) back = hist_n;
    again:
        for (i = 1; i < rows; i++) {                /* the title covers line 0 */
            int from = hist_n - back + i - 1;       /* line number, oldest = 0 */
            unsigned char *src = from < hist_n
                ? hist + (hist_next + HIST - hist_n + from) % HIST * LH * FB_STRIDE
                : under + (top + (from - hist_n) * LH) * FB_STRIDE;
            memcpy(fb + (top + i * LH) * FB_STRIDE, src, LH * FB_STRIDE);
        }
        bar(top, back == hist_n ? "Earlier text (this is the start)" : "Earlier text");
        show(0);
        k = raw_key(-1);
        if (k == K_NEXT && back > step) { back -= step; goto again; }
    } while (k == K_PREV);
    memcpy(fb, under, FB_SIZE);
    return k == K_NEXT || k == K_BACK ? 0 : k;
}

/* ---------------------------------------------------------------- keyboard */

static const char sym_keys[] = "qwertyuiopasdfghjklzxcvbnm12340";
static const char sym_out[]  = "?!'\",;:-()&*+=#$%/_<>[]\\~^\1\2\3\4\5";     /* 1-4 arrows, 5 Esc */

static int shift_char(int c)        /* what Shift plus a non-letter key gives */
{
    static const char in[] = "1234567890./@", out[] = "!@#$%^&*(),?\"";
    const char *p = c ? strchr(in, c) : 0;
    return p ? out[p - in] : toupper(c);
}

static int hot_key(int c)
{
    switch (c) {
    case 'r': return ZC_HKEY_RECORD;
    case 'p': return ZC_HKEY_PLAYBACK;
    case 's': return ZC_HKEY_SEED;
    case 'u': return ZC_HKEY_UNDO;
    case 'n': return ZC_HKEY_RESTART;
    case 'x': return K_BACK;
    case 'd': return ZC_HKEY_DEBUG;
    case 'h': return K_HELP;
    }
    return 0;
}

/* Wait for a key and translate it; 0 = time is up. Shift and Alt can be held, or tapped first. */
static int raw_key(int ms)
{
    static int shift, alt, used;    /* 0 up, 1 down, 2 tapped: applies to the next key */
    int e, c, s, a;

    while ((e = key_wait(ms)) >= 0) {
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
        case KEY_ENTER: case KEY_WHEEL_CLICK: return ZC_RETURN;
        case KEY_BKSP: return s || a ? K_DEL_LINE : ZC_BACKSPACE;
        case KEY_BACK: case KEY_HOME: return K_BACK;
        case KEY_FONT: return K_REFRESH;
        case KEY_SYM: return K_SYM;
        case KEY_PREV: return K_PREV;
        case KEY_NEXT_LEFT: case KEY_NEXT_RIGHT: return K_NEXT;
        case KEY_WHEEL_UP: return ZC_ARROW_UP;
        case KEY_WHEEL_DOWN: return ZC_ARROW_DOWN;
        }
        c = key_char(c);
        if (!c) { printf("key %d has no use here\n", e); continue; }
        if (a) c = hot_key(c);
        else if (s) c = shift_char(c);
        if (c) return c;
    }
    return 0;
}

/* Draw a box of lines over the screen, away from the cursor. Undo with memcpy(fb, under). */
static void panel(const char *title, const char *const *line, int n)
{
    int h = (n + 1) * LH + 16, y = cy < FB_H / 2 ? FB_H - h : 0, i;

    memcpy(under, fb, FB_SIZE);
    fb_rect(0, y, FB_W, h, WHITE);
    bar(y, title);
    for (i = 0; i < n; i++) {
        const char *s = line[i], *tab = strchr(s, '\t');
        int ly = y + LH + 10 + i * LH;
        if (tab) {                  /* key, then explanation in a second column */
            char key[40];
            sprintf(key, "%.*s", (int)(tab - s), s);
            text_draw(ox, ly, &F[TEXT_BOLD], BLACK, key);
            text_draw(ox + 20 * CW, ly, &F[0], BLACK, tab + 1);
        } else
            text_draw(ox, ly, &F[TEXT_FIXED], BLACK, s);
    }
    fb_rect(0, y ? y : h - 3, FB_W, 3, BLACK);
}

static int ask_symbol(void)
{
    static const char *const line[] = {
        "Q ?   W !   E '   R \"   T ,   Y ;   U :", "I -   O (   P )   A &   S *   D +   F =",
        "G #   H $   J %   K /   L _   Z <   X >", "C [   V ]   B \\   N ~   M ^",
        "1 left  2 up  3 down  4 right  0 Esc" };
    static const int special[] = { 0, ZC_ARROW_LEFT, ZC_ARROW_UP, ZC_ARROW_DOWN, ZC_ARROW_RIGHT, ZC_ESCAPE };
    const char *p;
    int k;

    panel("Symbols: press the letter beside it", line, 5);
    show(0);
    k = raw_key(-1);
    memcpy(fb, under, FB_SIZE);
    p = k > 0 && k < 128 ? strchr(sym_keys, tolower(k)) : 0;
    if (!p) return 0;
    k = sym_out[p - sym_keys];
    return k < 6 ? special[k] : k;
}

static void help(void)
{
    static const char *const line[] = {
        "Next page\tcontinue at [MORE]", "Previous page\tread earlier text", "Wheel\tearlier commands",
        "Sym\tquotes and other symbols", "Shift + .  /  @\ttype  ,  ?  \"", "Shift + Backspace\terase the line",
        "Aa\tclean the screen", "Back or Home\tleave the game", "Alt + U\tundo one turn",
        "Alt + N\tstart again", "",
        "Type SAVE and RESTORE to keep your place." };

    panel("Keys (press any key to go on)", line, 12);
    show(0);
    raw_key(-1);
    memcpy(fb, under, FB_SIZE);
}

static void save_settings(void)
{
    FILE *f = fopen("settings", "w");
    if (!f) { perror("settings"); return; }
    fprintf(f, "%d\n%s\n", cfg.size, cfg.last);
    fclose(f);
}

static void load_settings(void)
{
    FILE *f = fopen("settings", "r");
    char line[20];
    int size;

    if (!f) return;
    if (fgets(line, sizeof line, f)) {
        size = atoi(line);
        if (size >= 0 && size < TEXT_SIZES) cfg.size = size;
        if (fgets(cfg.last, sizeof cfg.last, f)) cfg.last[strcspn(cfg.last, "\r\n")] = 0;
    }
    fclose(f);
}

static void leave(int status)
{
    if (unsaved_file) sync();
    fflush(stdout);
    if (from_menu) {                /* start afresh, with the list of games */
        char *av[2] = { self, 0 };
        fb_close(); key_close();
        execv(self, av);
        perror("restart");
    }
    exit(status);
}

/* The next key a game may see. Everything that works in any state is dealt with here.
 * k = a key that was read already, or 0. */
static int game_key(int ms, int k)
{
    if (k) goto decided;
    for (;;) {
        if (unsaved_file) { sync(); unsaved_file = 0; }         /* saved games reach the flash */
        show(0);
        k = raw_key(ms);
    decided:
        switch (k) {
        case K_REFRESH: show(1); break;
        case K_PREV: k = scrollback(); if (k) goto decided; break;
        case K_SYM: k = ask_symbol(); if (k) return k; break;
        case K_HELP: help(); break;
        case K_BACK: {
            static const char *const line[1] = { "Y = leave,  any other key = keep playing" };
            panel("Leave the game? Anything since your last SAVE is lost.", line, 1);
            show(0);
            k = raw_key(-1);
            memcpy(fb, under, FB_SIZE);
            if (k == 'y' || k == 'Y') leave(0);
            show(1);                /* or a ghost of the question stays */
            break;
        }
        default: return k;
        }
    }
}

/* ---------------------------------------------------------------- os_* text */

int os_font_data(int font, int *height, int *width)
{
    if (font != 0 && font != TEXT_FONT && font != FIXED_WIDTH_FONT) return 0;
    *height = LH;
    *width = CW;                    /* for every font: the core counts columns with it */
    return 1;
}

void os_set_font(int f) { if (f) zfont = f; }
void os_set_text_style(int s) { zstyle = s; }
int os_get_text_style(void) { return zstyle; }
void os_set_colour(int UNUSED(f), int UNUSED(b)) {}
int os_from_true_colour(zword UNUSED(c)) { return DEFAULT_COLOUR; }
zword os_to_true_colour(int i) { return i == WHITE_COLOUR ? 0x7fff : 0; }
int os_peek_colour(void) { return WHITE_COLOUR; }
void os_set_cursor(int y, int x) { cy = y - 1; cx = x - 1; }
int os_check_unicode(int UNUSED(font), zchar c) { return text_has(c) ? c < 127 ? 3 : 1 : 0; }

int os_char_width(zchar c)
{
    const struct font *f = font_for(zfont, zstyle);
    int w = text_char_width(f, ' ');
    return c == ZC_INDENT ? 3 * w : c == ZC_GAP ? 2 * w : text_char_width(f, c);
}

int os_string_width(const zchar *s)
{
    int w = 0, font = zfont, style = zstyle;

    for (; *s; s++)                 /* measure in the styles the string itself switches to */
        if (*s == ZC_NEW_STYLE) os_set_text_style(*++s);
        else if (*s == ZC_NEW_FONT) os_set_font(*++s);
        else w += os_char_width(*s);
    zfont = font; zstyle = style;
    return w;
}

void os_display_char(zchar c)
{
    int w = os_char_width(c), rev = zstyle & REVERSE_STYLE, x = cx;

#ifdef SIM                          /* test builds also write the text to a file */
    static FILE *t; static int ty = -1;
    if (!t) t = fopen("text", "a");
    if (cy != ty || !x) fputc('\n', t);
    ty = cy;
    fputc(c < 32 ? ' ' : c < 256 ? c : '?', t); fflush(t);
#endif

    if (cx < sw) {                  /* the core may run past the right edge */
        int x0 = x ? ox + x : 0, x1 = x + w >= sw ? FB_W : ox + x + w;      /* include margins */
        int y0 = cy ? oy + cy : 0;
        fb_rect(x0, y0, x1 - x0, oy + cy + LH - y0, rev ? BLACK : WHITE);
        if (c != ZC_INDENT && c != ZC_GAP && x + w <= sw + 2)
            text_char(ox + x, oy + cy, font_for(zfont, zstyle), rev ? WHITE : BLACK, c);
    }
    cx += w;
}

void os_display_string(const zchar *s)
{
    for (; *s; s++)
        if (*s == ZC_NEW_STYLE) os_set_text_style(*++s);
        else if (*s == ZC_NEW_FONT) os_set_font(*++s);
        else os_display_char(*s);
}

/* Areas that touch an edge of the text area include the margin beyond it. */
void os_erase_area(int top, int left, int bottom, int right, int UNUSED(win))
{
    int x0 = left <= 1 ? 0 : ox + left - 1, x1 = right >= sw ? FB_W : ox + right;
    int y0 = top <= 1 ? 0 : oy + top - 1, y1 = bottom >= sh ? FB_H : oy + bottom;
    fb_rect(x0, y0, x1 - x0, y1 - y0, WHITE);
}

void os_scroll_area(int top, int left, int bottom, int right, int units)
{
    int y0 = oy + top - 1, y1 = oy + bottom, n = units < 0 ? -units : units, keep = y1 - y0 - n;

    if (!units) return;
    if (keep <= 0) { os_erase_area(top, left, bottom, right, 0); return; }
    if (left <= 1 && right >= sw) {
        if (units == LH) { hist_top = y0; hist_add(y0); }
        memmove(fb + (units > 0 ? y0 : y0 + n) * FB_STRIDE, fb + (units > 0 ? y0 + n : y0) * FB_STRIDE,
                keep * FB_STRIDE);
    } else {                        /* only V6 games scroll part of a line */
        int i, x, y;
        for (i = 0; i < keep; i++) {
            y = units > 0 ? y0 + i : y1 - 1 - i;
            for (x = ox + left - 1; x < ox + right; x++)
                fb_pixel(x, y, fb[(y + units) * FB_STRIDE + x / 4] >> (6 - 2 * (x & 3)));
        }
    }
    if (units > 0) os_erase_area(bottom - n + 1, left, bottom, right, 0);
    else os_erase_area(top, left, top + n - 1, right, 0);
}

bool os_repaint_window(int UNUSED(win), int UNUSED(a), int UNUSED(b), int UNUSED(c), int UNUSED(d),
                       int UNUSED(e)) { return FALSE; }

/* --------------------------------------------------------------- os_* input */

static void cursor_bar(int on)
{
    if (cx < sw - 1) fb_rect(ox + cx, oy + cy + 2, 2, LH - 4, on ? BLACK : WHITE);
}

static int to_ms(int tenths) { return tenths ? tenths * 100 : -1; }

zchar os_read_key(int timeout, int cursor)
{
    int k;

    if (cursor) cursor_bar(1);
    do {
        k = game_key(to_ms(timeout), 0);
        if (k == K_NEXT) k = ' ';
        if (k == K_DEL_LINE) k = ZC_BACKSPACE;
    } while (k >= K_BACK);
    if (cursor) cursor_bar(0);
    return k;
}

void os_more_prompt(void)
{
    int font = zfont, style = zstyle, x = cx;
    const char *p = "[MORE]";

    zfont = TEXT_FONT; zstyle = REVERSE_STYLE;
    while (*p) os_display_char((zchar)*p++);
    show(0);
    while (key_wait(0) >= 0) ;      /* a second impatient press must not skip a page */
    os_read_key(0, FALSE);
    os_erase_area(cy + 1, x + 1, cy + LH, cx, 0);
    cx = x; zfont = font; zstyle = style;
}

#define OLD 20                      /* earlier commands */
static zchar old[OLD][INPUT_BUFFER_SIZE];
static int old_n;

static int zlen(const zchar *s) { int n = 0; while (s[n]) n++; return n; }
static void zcopy(zchar *to, const zchar *s, int max)
{
    while (*s && max-- > 0) *to++ = *s++;
    *to = 0;
}

/* Draw the line being typed from x0 on; if it is too long, only its end. Leaves cx after it. */
static void draw_input(const zchar *buf, int x0)
{
    int from = 0, w = os_string_width(buf);

    while (w > sw - x0 - 3 && buf[from]) w -= os_char_width(buf[from++]);
    os_erase_area(cy + 1, x0 + 1, cy + LH, sw, 0);
    cx = x0;
    os_display_string(buf + from);
}

/* Every place the cursor has been leaves a ghost, so it hides while the player types. */
#define PAUSE 2000                  /* ms without a key before it comes back */

zchar os_read_line(int max, zchar *buf, int timeout, int UNUSED(width), int continued)
{
    static int pos;                 /* place in the list of earlier commands */
    static int idle;                /* ms since the last key; goes on across timeouts */
    int n = zlen(buf), w = os_string_width(buf), x0 = cx - w, k, on, wait, left = to_ms(timeout);

    if (x0 < 0) x0 = 0;
    if (!continued) { pos = old_n; idle = 0; }
    if (max >= INPUT_BUFFER_SIZE) max = INPUT_BUFFER_SIZE - 1;
    for (;;) {
        draw_input(buf, x0);
        on = !n || idle >= PAUSE;
        cursor_bar(on);
        wait = on || (left >= 0 && left < PAUSE - idle) ? left : PAUSE - idle;
        k = game_key(wait, 0);
        if (k) { idle = 0; left = to_ms(timeout); }
        else {
            idle += wait;
            if (left < 0 || (left -= wait) > 0) continue;       /* only time for the cursor */
        }
        /* everything typed during the last screen update goes on screen together */
        for (;;) {
            if (k < K_BACK && is_terminator(k)) {
                draw_input(buf, x0);
                if (k == ZC_RETURN && n) {
                    if (!old_n || memcmp(old[(old_n - 1) % OLD], buf, (n + 1) * sizeof *buf))
                        zcopy(old[old_n++ % OLD], buf, INPUT_BUFFER_SIZE - 1);
                }
                return k;
            }
            if (k == ZC_BACKSPACE) { if (n) buf[--n] = 0; }
            else if (k == K_DEL_LINE || k == ZC_ESCAPE) buf[n = 0] = 0;
            else if (k == ZC_ARROW_UP || k == ZC_ARROW_DOWN) {
                int to = pos + (k == ZC_ARROW_UP ? -1 : 1);
                if (to >= 0 && to >= old_n - OLD && to <= old_n) {
                    pos = to;
                    if (pos == old_n) buf[0] = 0;
                    else zcopy(buf, old[pos % OLD], max);
                    n = zlen(buf);
                }
            } else if (k >= 32 && k < 127 && n < max) { buf[n++] = k; buf[n] = 0; }
            k = raw_key(0);
            if (!k) break;
            if (k >= K_BACK && k != K_DEL_LINE) {       /* these need the screen up to date */
                draw_input(buf, x0);
                cursor_bar(!n);
                show(0);
                k = game_key(to_ms(timeout), k);
            }
        }
    }
}

/* ------------------------------------------------------------------- files */

static const char *base_name(const char *s)
{
    const char *p = strrchr(s, '/');
    return p ? p + 1 : s;
}

static const char *extension(int flag)
{
    switch (flag) {
    case FILE_SAVE: case FILE_RESTORE: return EXT_SAVE;
    case FILE_SCRIPT: return EXT_SCRIPT;
    case FILE_RECORD: case FILE_PLAYBACK: return EXT_COMMAND;
    }
    return EXT_AUX;
}

struct listing { const char *ext; int n; };
static void print_saved(const char *file, void *arg)
{
    struct listing *l = arg;
    char name[80], *dot;

    snprintf(name, sizeof name, "%s", file);
    if (!(dot = strrchr(name, '.')) || strcasecmp(dot, l->ext) || dot == name || name[0] == '.') return;
    *dot = 0;
    print_string(l->n++ ? ", " : "Saved: ");
    print_string(name);
}

/* All files of a game live in saves/GAME/. The names shown and typed have no path or extension. */
char *os_read_file_name(const char *default_name, int flag)
{
    static char path[300];
    char dir[120], name[64];
    const char *ext = extension(flag);
    int replay = istream_replay, record = ostream_record, i, n;
    zchar typed[41];

    snprintf(dir, sizeof dir, "saves/%.80s", f_setup.story_name);
    mkdir("saves", 0755);
    if (mkdir(dir, 0755) && errno != EEXIST) perror(dir);

    snprintf(name, sizeof name, "%.60s", base_name(default_name));
    n = strlen(name) - strlen(ext);
    if (n > 0 && !strcasecmp(name + n, ext)) name[n] = 0;

    istream_replay = 0; ostream_record = 0;
    if (flag != FILE_NO_PROMPT) {
        if (flag == FILE_RESTORE || flag == FILE_PLAYBACK) {
            struct listing l = { ext, 0 };
            dir_list(dir, print_saved, &l);
            print_string(l.n ? "\n" : "Nothing saved yet.\n");
        }
        print_string("Name (just Enter for \"");
        print_string(name);
        print_string("\"): ");
        read_string(40, typed);
        for (i = n = 0; typed[i]; i++)          /* only characters every file system likes */
            if (typed[i] < 127 && (isalnum(typed[i]) || strchr(" -_", typed[i])))
                name[n++] = typed[i];
        if (n) name[n] = 0;
    }
    snprintf(path, sizeof path, "%s/%s%s", dir, name, ext);
    if ((flag == FILE_SAVE || flag == FILE_SAVE_AUX || flag == FILE_RECORD) && !access(path, F_OK)
        && !read_yes_or_no("Replace the one with that name")) path[0] = 0;
    istream_replay = replay; ostream_record = record;
    unsaved_file = 1;
    return path[0] ? path : NULL;
}

/* A plain story file, or the game inside a Blorb (.zblorb) archive. */
FILE *os_load_story(void)
{
    FILE *f = fopen(f_setup.story_file, "rb");
    unsigned char h[12];

    if (!f) return NULL;
    story_base = 0; story_len = -1;
    if (fread(h, 1, 12, f) == 12 && !memcmp(h, "FORM", 4) && !memcmp(h + 8, "IFRS", 4)) {
        for (;;) {
            unsigned long len;
            if (fread(h, 1, 8, f) != 8) os_fatal("There is no Z-machine game in this Blorb file");
            len = (unsigned long)h[4] << 24 | h[5] << 16 | h[6] << 8 | h[7];
            if (!memcmp(h, "ZCOD", 4)) { story_base = ftell(f); story_len = len; break; }
            if (len > 0x7fffff0 || fseek(f, len + (len & 1), SEEK_CUR))
                os_fatal("There is no Z-machine game in this Blorb file");
        }
    }
    fseek(f, story_base, SEEK_SET);
    return f;
}

int os_storyfile_seek(FILE *f, long offset, int whence)
{
    if (whence == SEEK_SET) offset += story_base;
    if (whence == SEEK_END && story_len >= 0) { offset += story_base + story_len; whence = SEEK_SET; }
    return fseek(f, offset, whence);
}

int os_storyfile_tell(FILE *f) { return ftell(f) - story_base; }

/* ----------------------------------------------------------- list of games */

#define GAMES 200
static char *game[GAMES];
static int games;

static int by_name(const void *a, const void *b) { return strcasecmp(*(char **)a, *(char **)b); }

static void add_game(const char *name, void *UNUSED(arg))
{
    static const char *const ext[] = { ".z1", ".z2", ".z3", ".z4", ".z5", ".z7", ".z8", ".zblorb", ".zlb", 0 };
    const char *dot = strrchr(name, '.');
    int i;

    if (!dot || name[0] == '.' || games == GAMES) return;           /* "._x": macOS droppings */
    for (i = 0; ext[i] && strcasecmp(dot, ext[i]); i++) ;
    if (ext[i]) game[games++] = strdup(name);
}

static void find_games(void)
{
    if (dir_list("games", add_game, 0)) perror("games");
    qsort(game, games, sizeof *game, by_name);
}

static void center(int y, int style, const char *s)
{
    text_draw((FB_W - text_width(&F[style], s)) / 2, y, &F[style], BLACK, s);
}

static void draw_list(int sel, int rows, int top)
{
    int i, first = sel / rows * rows;
    char s[100];

    fb_clear(WHITE);
    center(LH / 2, TEXT_BOLD, "Interactive Fiction");
    fb_rect(ox, LH * 2 - 4, sw, 2, BLACK);
    for (i = first; i < games && i < first + rows; i++) {
        int y = top + (i - first) * (LH + 8), n = i - first + 1, x;
        if (i == sel)               /* a small arrow: a black bar would leave bars of ghost */
            for (x = 0; x < 10; x++) fb_rect(ox + x, y + LH / 2 - 6 + x, 1, 21 - 2 * x, BLACK);
        if (n < 10) { sprintf(s, "%d", n); text_draw(ox + 22, y + 4, &F[0], BLACK, s); }
        snprintf(s, sizeof s, "%.90s", game[i]);
        *strrchr(s, '.') = 0;
        for (x = strlen(s); x && text_width(&F[0], s) > sw - 54; ) s[--x] = 0;
        text_draw(ox + 54, y + 4, &F[0], BLACK, s);
    }
    if (games > rows) {
        sprintf(s, "Page %d of %d", sel / rows + 1, (games - 1) / rows + 1);
        center(FB_H - 4 * LH - 16, 0, s);
    }
    if (!games) {
        center(top + LH, 0, "No games found.");
        center(top + LH * 2, 0, "Copy some to homebrew/Frotz/games over USB:");
        center(top + LH * 3, 0, "files ending in .z3, .z5, .z8 or .zblorb");
    }
    fb_rect(ox, FB_H - 3 * LH - 12, sw, 2, BLACK);
    center(FB_H - 3 * LH - 4, 0, "Wheel or number: choose.  Enter: play.");
    center(FB_H - 2 * LH - 4, 0, "Aa: text size.  Back: leave.");
    center(FB_H - LH - 4, 0, "While playing, Alt + H shows the keys.");
}

static char *choose_game(void)
{
    int sel = 0, k, rows, top;

    find_games();
    for (k = 0; k < games; k++) if (!strcmp(game[k], cfg.last)) sel = k;
    for (;;) {
        top = LH * 2 + 8;
        rows = (FB_H - 4 * LH - 20 - top) / (LH + 8);
        k = raw_key(0);             /* turns of the wheel during an update are drawn together */
        if (!k) {
            draw_list(sel, rows, top);
            show(0);
            k = raw_key(-1);
        }
        if (k == K_BACK) return NULL;
        if (k == K_REFRESH) { use_size((cfg.size + 1) % TEXT_SIZES); save_settings(); continue; }
        if (!games) continue;
        if (k == ZC_ARROW_UP && sel > 0) sel--;
        if (k == ZC_ARROW_DOWN && sel < games - 1) sel++;
        if (k == K_NEXT && sel / rows < (games - 1) / rows) sel = (sel / rows + 1) * rows;
        if (k == K_PREV && sel >= rows) sel = (sel / rows - 1) * rows;
        if (k >= '1' && k <= '9' && k - '1' < rows && sel / rows * rows + k - '1' < games) {
            sel = sel / rows * rows + k - '1';
            k = ZC_RETURN;
        }
        if (k == ZC_RETURN) {
            char *path = malloc(strlen(game[sel]) + 7);
            sprintf(path, "games/%s", game[sel]);
            snprintf(cfg.last, sizeof cfg.last, "%s", game[sel]);
            save_settings();
            fb_clear(WHITE);
            return path;
        }
    }
}

/* ------------------------------------------------------- starting, stopping */

void os_init_setup(void)
{
    catch_faults();
    setvbuf(stdout, NULL, _IOLBF, 0);           /* so that a crash doesn't lose the log */
    load_settings();
    use_size(cfg.size);
    if (fb_open() || key_open()) exit(1);
    while (key_wait(0) >= 0) ;
}

static char *with(const char *ext)
{
    char *s = malloc(strlen(f_setup.story_name) + strlen(ext) + 1);
    return strcat(strcpy(s, f_setup.story_name), ext);
}

/* usage: frotz [STORY]; without one, show the list in games/ */
void os_process_arguments(int argc, char *argv[])
{
    char *p;

    self = argv[0];
    if (argc > 1) f_setup.story_file = argv[1];
    else {
        f_setup.story_file = choose_game();
        if (!f_setup.story_file) leave(0);
        from_menu = 1;
    }
    f_setup.story_name = strdup(base_name(f_setup.story_file));
    if ((p = strrchr(f_setup.story_name, '.'))) *p = 0;
    f_setup.save_name = with(EXT_SAVE);
    f_setup.script_name = with(EXT_SCRIPT);
    f_setup.command_name = with(EXT_COMMAND);
    f_setup.aux_name = with(EXT_AUX);
    printf("playing %s\n", f_setup.story_file);
}

void os_init_screen(void)
{
    if (z_header.version == V6) os_fatal("Games with pictures (version 6) don't work here");
    if (z_header.version == V3) z_header.config |= CONFIG_SPLITSCREEN | CONFIG_PROPORTIONAL;
    if (z_header.version >= V4)
        z_header.config |= CONFIG_BOLDFACE | CONFIG_EMPHASIS | CONFIG_FIXED | CONFIG_TIMEDINPUT;
    if (z_header.version >= V5) {
        z_header.config &= ~CONFIG_COLOUR;
        z_header.flags &= ~(GRAPHICS_FLAG | MOUSE_FLAG | COLOUR_FLAG | SOUND_FLAG | MENU_FLAG);
        if (f_setup.undo_slots == 0) z_header.flags &= ~UNDO_FLAG;
    }
    z_header.interpreter_number = INTERP_DEC_20;
    z_header.interpreter_version = 'F';
    z_header.screen_width = sw;
    z_header.screen_height = sh;
    z_header.font_width = CW;
    z_header.font_height = LH;
    z_header.screen_cols = sw / CW;
    z_header.screen_rows = sh / LH;
    z_header.default_foreground = BLACK_COLOUR;
    z_header.default_background = WHITE_COLOUR;
    fb_clear(WHITE);
}

void os_restart_game(int UNUSED(stage)) {}

int os_random_seed(void)
{
    long tv[2];
    char *s = getenv("FROTZ_SEED");         /* for repeatable tests */

    if (s) return atoi(s);
    syscall(__NR_gettimeofday, tv, 0);
    return (tv[0] ^ tv[1]) & 0x7fff;
}

void os_reset_screen(void)
{
    os_set_text_style(0);
    print_string("[The game has ended. Press any key.]");
    flush_buffer();
    show(0);
    while (key_wait(0) >= 0) ;
    raw_key(-1);
}

void os_quit(int status) { leave(status); }

void os_warn(const char *s, ...)
{
    va_list m;
    char text[160];

    va_start(m, s);
    vsnprintf(text, sizeof text, s, m);
    va_end(m);
    fprintf(stderr, "Warning: %s\n", text);
    print_string("Warning: ");
    print_string(text);
    new_line();
}

void os_fatal(const char *s, ...)
{
    va_list m;
    static char text[160];
    static const char *const line[1] = { text };

    va_start(m, s);
    vsnprintf(text, sizeof text, s, m);
    va_end(m);
    fprintf(stderr, "Fatal: %s\n", text);
    if (fb) {
        int fixed = strlen(text) > (size_t)(sw / CW);
        cy = FB_H;
        panel(fixed ? text : "This game can't go on (press any key)", line, 1);
        show(0);
        while (key_wait(0) >= 0) ;
        raw_key(-1);
    }
    leave(1);
}

/* no sound, pictures or mouse */
void os_beep(int UNUSED(n)) {}
void os_init_sound(void) {}
void os_prepare_sample(int UNUSED(n)) {}
void os_finish_with_sample(int UNUSED(n)) {}
void os_start_sample(int UNUSED(n), int UNUSED(v), int UNUSED(r), zword UNUSED(e)) {}
void os_stop_sample(int UNUSED(n)) {}
void os_draw_picture(int UNUSED(p), int UNUSED(y), int UNUSED(x)) {}
int os_picture_data(int UNUSED(p), int *h, int *w) { *h = *w = 0; return 0; }
void os_tick(void) {}
