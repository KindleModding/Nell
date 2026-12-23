/* Simon Tatham's Puzzles on the Kindle 1: list of puzzles, menus, keys, saving. */
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>
#include "gfx.h"
#include "games.h"
#include "k1key.h"
#include "k1midend.h"

static int IDLE_SAVE = 60;              /* seconds without a key: save */
static int IDLE_LEAVE = 10 * 60;        /* ... leave, so that the Kindle can sleep */
#define TOP 38                  /* first row of the puzzle area */
#define STATUS_Y (TOP + CANVAS_H + 2)
#define KEYS_Y (FB_H - 2 * SMALL->height - 6)
#define SMALL (&text_fonts[0][0])
#define NORMAL (&text_fonts[1][0])
#define BOLD (&text_fonts[1][TEXT_BOLD])
#define BIG (&text_fonts[2][TEXT_BOLD])
enum { K_BACK = 0x10000, K_CLEAN, K_MENU, K_PREV, K_NEXT, K_UP, K_DOWN, K_IDLE, K_STOP };

/* ---- system ---- */

static volatile int stopping;
static void on_stop(int s) { stopping = 1; }

void fatal(const char *fmt, ...)
{
    va_list a;
    va_start(a, fmt); vprintf(fmt, a); va_end(a);
    putchar('\n');
    exit(1);
}

static long seconds(void)               /* raw call: see "Library traps" in docs/screen-and-keys.md */
{
    long tv[2];
    syscall(__NR_gettimeofday, tv, 0);
    return tv[0];
}

void get_random_seed(void **seed, int *n)
{
    unsigned char *b = snewn(20, unsigned char);
    int fd = open("/dev/urandom", O_RDONLY);

    memset(b, 0, 20);
    if (fd < 0 || read(fd, b, 20) != 20) { long t[2]; syscall(__NR_gettimeofday, t, 0); memcpy(b, t, sizeof t); }
    if (fd >= 0) close(fd);
#ifdef SIM
    if (getenv("PZ_SEED")) { static int k; memset(b, 0, 20); sprintf((char *)b, "%.10s %d", getenv("PZ_SEED"), k++ % 1000000); }
#endif
    *seed = b; *n = 20;
}

/* Animations are skipped: the screen needs half a second per picture. */
void activate_timer(frontend *fe) {}
void deactivate_timer(frontend *fe) {}
void frontend_default_colour(frontend *fe, float *c) { c[0] = c[1] = c[2] = 1.0F; }

/* ---- screen ---- */

static unsigned char shown[FB_SIZE];
static int erased, want_clean = 1;
#define ERASED_AT_ONCE 3000     /* bytes in which black turned white: that leaves ghosts, */
#define ERASED_IN_ALL 8000      /* which only a full update clears */

static void show(void)
{
    int x0 = FB_STRIDE, x1 = -1, y0 = -1, y1 = -1, x, y, gone = 0;

    for (y = 0; y < FB_H; y++) {
        unsigned char *a = fb + y * FB_STRIDE, *b = shown + y * FB_STRIDE;
        if (!memcmp(a, b, FB_STRIDE)) continue;
        if (y0 < 0) y0 = y;
        y1 = y;
        for (x = 0; x < FB_STRIDE; x++) if (a[x] != b[x]) {
            if (x < x0) x0 = x;
            if (x > x1) x1 = x;
            if (b[x] & ~a[x]) gone++;
        }
    }
    if (y0 < 0 && !want_clean) return;
    erased += gone;
    if (want_clean || gone > ERASED_AT_ONCE || erased > ERASED_IN_ALL) {
        erased = want_clean = 0;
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

static void triangle(int x, int y, int h)       /* small arrow pointing right */
{
    int i;
    for (i = 0; i < h; i++) fb_rect(x, y + i, (i < h / 2 ? i : h - 1 - i) + 1, 1, BLACK);
}

/* text in lines of at most w pixels; '\n' starts a new one. Returns y after it, or draws nothing if !draw.
 * Stops before y passes bottom; *rest is then what is left. */
static int wrapped(int x, int y, int w, int bottom, const struct font *f, const char *s, const char **rest)
{
    while (*s && y + f->height <= bottom) {
        const char *p = s, *end = 0;
        char line[200];
        int width = 0;
        while (*p && *p != '\n' && p - s < 199) {
            width += text_char_width(f, (unsigned char)*p);
            if (width > w) break;
            p++;
            if (!*p || *p == ' ' || *p == '\n') end = p;
        }
        if (!end) end = p > s ? p : *s == '\n' ? s : s + 1;
        memcpy(line, s, end - s); line[end - s] = 0;
        text_draw(x, y, f, BLACK, line);
        y += *line ? f->height : f->height / 2;
        s = end;
        if (*s == ' ' || *s == '\n') s++;
    }
    if (rest) *rest = s;
    return y;
}

static void page(const char *title, const char *hint)
{
    fb_clear(WHITE);
    text_draw(20, 6, BIG, BLACK, title);
    fb_rect(0, TOP + 2, FB_W, 2, BLACK);
    fb_rect(0, FB_H - SMALL->height - 10, FB_W, 1, BLACK);
    text_draw(20, FB_H - SMALL->height - 4, SMALL, BLACK, hint);
    want_clean = 1;
}

/* ---- keys ---- */

/* Next key, translated; Shift and Alt can be held, or tapped first. *mods: MOD_SHFT, MOD_CTRL (Alt). */
static int key(int secs, int *mods)
{
    static int shift, alt, used;        /* 0 up, 1 down, 2 tapped: applies to the next key */
    long left = secs;
    int e, c;

    for (;;) {
        if (stopping) return K_STOP;
        e = key_wait(secs ? 1000 : 0);
        if (e < 0) {
            if (--left <= 0) return K_IDLE;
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
        *mods = (shift ? MOD_SHFT : 0) | (alt ? MOD_CTRL : 0);
        used = 1;
        if (shift == 2) shift = 0;
        if (alt == 2) alt = 0;
        switch (c) {
        case KEY_ENTER: case KEY_WHEEL_CLICK: return '\n';
        case KEY_BKSP: return '\b';
        case KEY_BACK: case KEY_HOME: return K_BACK;
        case KEY_FONT: return K_CLEAN;
        case KEY_SYM: return K_MENU;
        case KEY_PREV: return K_PREV;
        case KEY_NEXT_LEFT: case KEY_NEXT_RIGHT: return K_NEXT;
        case KEY_WHEEL_UP: return K_UP;
        case KEY_WHEEL_DOWN: return K_DOWN;
        }
        if ((c = key_char(c))) return c;
    }
}

static int queued = -1, queued_mods;
static int more_keys(void)              /* look ahead, so that quick keys cost one update */
{
    if (queued < 0) { queued = key(0, &queued_mods); if (queued == K_IDLE) queued = -1; }
    return queued >= 0;
}
static int next_key(int *mods)          /* shows the screen first if no key is waiting */
{
    int k;
    if (!more_keys()) { show(); k = key(IDLE_LEAVE, mods); }
    else { k = queued; *mods = queued_mods; queued = -1; }
    if (k == K_IDLE) { stopping = 1; k = K_STOP; }
    if (k == K_CLEAN) want_clean = 1;
    return k;
}

/* ---- lists ---- */

struct row { const char *text, *note; int mark; };
#define ROW_H 34
#define ROWS 20

static void draw_arrow(int slot, int on)
{
    int y = TOP + 14 + slot * ROW_H;
    fb_rect(8, y, 18, ROW_H, WHITE);
    if (on) triangle(12, y + 6, 17);
}

/* Returns the chosen row, or -1. Letters jump to the next name if "jump". */
static int choose(const char *title, const char *hint, const struct row *r, int n, int at, int jump)
{
    int first = -1, i, k, mods, was = -1;

    if (at < 0 || at >= n) at = 0;
    for (;;) {
        if (at / ROWS * ROWS != first) {
            char head[120];
            first = at / ROWS * ROWS;
            if (n > ROWS) snprintf(head, sizeof head, "%s   (page %d of %d)", title, first / ROWS + 1, (n - 1) / ROWS + 1);
            page(n > ROWS ? head : title, hint);
            for (i = 0; i < ROWS && first + i < n; i++) {
                int y = TOP + 14 + i * ROW_H;
                const struct row *q = r + first + i;
                text_draw(34, y, !q->note && !jump ? NORMAL : text_width(BOLD, q->text) < 440 ? BOLD : SMALL, BLACK, q->text);
                if (q->note) text_draw(jump ? 180 : 566 - text_width(SMALL, q->note), y + 3, SMALL, BLACK, q->note);
                if (q->mark) fb_rect(574, y + 9, 9, 9, BLACK);
            }
            was = -1;
        }
        if (at != was) {
            if (was >= 0) draw_arrow(was - first, 0);
            draw_arrow(at - first, 1);
            was = at;
        }
        k = next_key(&mods);
        if (!jump) k = k == 'w' ? K_UP : k == 's' ? K_DOWN : k;
        switch (k) {
        case K_UP: if (at > 0) at--; break;
        case K_DOWN: if (at < n - 1) at++; break;
        case K_PREV: if (first) at = first - ROWS; else at = 0; break;
        case K_NEXT: at = first + ROWS < n ? first + ROWS : n - 1; break;
        case '\n': return at;
        case K_BACK: case K_STOP: return -1;
        default:
            if (jump && k < 128) for (i = 1; i <= n; i++)
                if (tolower((unsigned char)r[(at + i) % n].text[0]) == k) { at = (at + i) % n; break; }
        }
    }
}

static void read_text(const char *title, const char *s)
{
    const char *from[20] = { s }, *rest;
    int at = 0, k, mods;

    for (;;) {
        char head[120];
        snprintf(head, sizeof head, "%s%s", title, at ? " (continued)" : "");
        page(head, "Next page, Previous page. Back returns.");
        wrapped(20, TOP + 14, FB_W - 40, FB_H - SMALL->height - 14, NORMAL, from[at], &rest);
        k = next_key(&mods);
        if (k == K_BACK || k == K_STOP || k == K_MENU) return;
        if ((k == K_NEXT || k == '\n' || k == K_DOWN || k == ' ') && *rest && at < 19) from[++at] = rest;
        else if (k == '\n' || k == K_NEXT) return;
        else if ((k == K_PREV || k == K_UP) && at) at--;
    }
}

static void message(const char *title, const char *s) { read_text(title, s); }

/* One line of input, in place. Returns 0 if given up. */
static int ask_line(const char *title, const char *what, char *buf, int size)
{
    int k, mods, n = strlen(buf);

    page(title, "Type a value, then Enter. Backspace deletes. Back gives up.");
    text_draw(34, TOP + 30, BOLD, BLACK, what);
    for (;;) {
        int y = TOP + 34 + BOLD->height + 6;
        fb_rect(34, y, 530, BIG->height + 12, WHITE);
        fb_rect(34, y + BIG->height + 10, 530, 2, BLACK);
        text_draw(text_draw(38, y + 4, BIG, BLACK, buf), y + 4, BIG, BLACK, "_");
        k = next_key(&mods);
        if (k == K_BACK || k == K_STOP) return 0;
        if (k == '\n') return 1;
        if (k == '\b') { if (n) buf[--n] = 0; }
        else if (k > ' ' && k < 127 && n < size - 1 && n < 30) { buf[n++] = k; buf[n] = 0; }
    }
}

/* ---- one puzzle ---- */

static const struct entry *E;
static midend *me;
static int W, H, spot = -1, dirty;      /* size on the canvas; where the walking cursor is; something to save */

static int walking(int dir, int *x, int *y)     /* moves the cursor where a puzzle has none; else returns 0 */
{
    if (!strcmp(E->id, "loopy")) k1_loopy_walk(k1_state(me), k1_drawstate(me), &spot, dir, x, y);
    else if (!strcmp(E->id, "mines") && k1_mines_needs_walk(k1_drawstate(me)))
        k1_mines_walk(k1_state(me), k1_drawstate(me), &spot, dir, x, y);
    else return 0;
    return 1;
}

static const char *file_name(const char *id, const char *ext)
{
    static char s[64];
    sprintf(s, "save/%s.%s", id, ext);
    return s;
}

static bool from_file(void *f, void *buf, int len) { return (int)fread(buf, 1, len, f) == len; }
static void to_file(void *f, const void *buf, int len) { fwrite(buf, 1, len, f); }

static void write_file(const char *id, const char *ext, void (*fill)(FILE *))
{
    char name[64];
    FILE *f = fopen("save/new", "wb");
    int bad;

    strcpy(name, file_name(id, ext));
    if (!f) { perror("save/new"); return; }
    fill(f);
    bad = ferror(f);
    if (fclose(f)) bad = 1;
    if (bad || syscall(__NR_rename, "save/new", name)) perror(name);
}
static void fill_game(FILE *f) { midend_serialise(me, to_file, f); }
static void fill_prefs(FILE *f) { midend_save_prefs(me, to_file, f); }
static void fill_last(FILE *f) { fprintf(f, "%s\n", E->id); }
static void save_game(void) { if (dirty) write_file(E->id, "sav", fill_game); dirty = 0; }

static void resize(void)
{
    W = CANVAS_W - 8; H = CANVAS_H;
    midend_size(me, &W, &H, false, 2.5);        /* as large as fits, up to 2.5 times the usual size */
    clear_canvas();
    midend_force_redraw(me);
}

static const char *preset_name(struct preset_menu *m, int id)
{
    int i;
    for (i = 0; i < m->n_entries; i++) {
        const char *s;
        if (m->entries[i].params && m->entries[i].id == id) return m->entries[i].title;
        if (m->entries[i].submenu && (s = preset_name(m->entries[i].submenu, id))) return s;
    }
    return 0;
}

static void draw_game(void)
{
    int x0 = (FB_W - W) / 2, y0 = TOP + (CANVAS_H - H) / 2, x = 0, y = 0, w = 0, h = 0, st = midend_status(me), i, limit;
    struct preset_menu *types = midend_get_presets(me, &limit);         /* must come before the next line */
    const char *type = preset_name(types, midend_which_preset(me));

    fb_clear(WHITE);
    x = text_draw(12, 4, BIG, BLACK, E->name);
    text_draw(x + 14, 9, SMALL, BLACK, type ? type : "Custom");
    if (st) {
        const char *s = st > 0 ? "SOLVED!" : "LOST";
        w = text_width(BIG, s) + 20;
        fb_rect(FB_W - w, 0, w, TOP - 6, BLACK);
        text_draw(FB_W - w + 10, 3, BIG, WHITE, s);
    }
    fb_rect(0, TOP - 5, FB_W, 1, BLACK);
    show_canvas(x0, y0, W, H);
    w = h = 0;
    if (walking(0, &x, &y)) {
        w = h = midend_tilesize(me) / 3 | 1;
        x -= w / 2; y -= w / 2;
    } else if (!midend_get_cursor_location(me, &x, &y, &w, &h)) w = 0;
    else if (!strcmp(E->id, "mines")) { x -= w / 2; y -= h / 2; }    /* that one gives the centre */
    if (!strcmp(E->id, "slant")) { i = w * 27 / 100; x += i; y += i; w -= 2 * i; h -= 2 * i; }   /* numbers sit on the corners */
    if (w > 0) for (i = -1; i < 4; i++) {       /* frame: white, then black, then white */
        int c = i < 0 || i == 3 ? WHITE : BLACK, a = x0 + x - i, b = y0 + y - i, ww = w + 2 * i, hh = h + 2 * i;
        if (!strcmp(E->id, "untangle") || !strcmp(E->id, "cube") || !strcmp(E->id, "fifteen")) break;  /* no need */
        fb_rect(a, b, ww, 1, c); fb_rect(a, b + hh - 1, ww, 1, c);
        fb_rect(a, b, 1, hh, c); fb_rect(a + ww - 1, b, 1, hh, c);
    }
    if (midend_wants_statusbar(me)) text_draw(12, STATUS_Y, NORMAL, BLACK, status_text);
    fb_rect(0, KEYS_Y - 3, FB_W, 1, BLACK);
    wrapped(12, KEYS_Y, FB_W - 20, FB_H, SMALL, E->keys, 0);
#ifdef SIM
    fprintf(stderr, "STATE %s type=%s status=%d moves=%d size=%dx%d tile=%d cursor=%d,%d,%d,%d bar=%s\n", E->id, type ? type : "?",
            st, k1_moves(me), W, H, midend_tilesize(me), x, y, w, h, status_text);
#endif
}

/* Make a new puzzle in a second process, so that Back can stop it: some kinds take long. */
static int generate(void)
{
    int fd[2], pid, k = 0, n, len = 0, size = 0, tenths = 0, mods, told = 0;
    char *data = 0;
    const char *err;

    k1_reseed(me);
    fflush(stdout);
    if (pipe(fd) || (pid = fork()) < 0) { perror("fork"); return 0; }
    if (!pid) { close(fd[0]); signal(SIGTERM, SIG_DFL); signal(SIGHUP, SIG_DFL); _exit(k1_generate(me, fd[1])); }
    close(fd[1]);
    fcntl(fd[0], F_SETFL, O_NONBLOCK);
    for (;;) {
        if (size - len < 4096) data = sresize(data, size += 65536, char);
        n = read(fd[0], data + len, size - len);
        if (n > 0) { len += n; continue; }
        if (!n || (errno != EAGAIN && errno != EINTR)) break;
        {   /* a tenth of a second; keys are looked at only once the notice is up */
            long ts[2] = { 0, 100000000 };
            syscall(__NR_nanosleep, ts, 0);
        }
        if (stopping) k = K_STOP;
        if (++tenths == 8 && !told) {
            told = 1;
            fb_clear(WHITE);
            text_draw(12, 4, BIG, BLACK, E->name);
            wrapped(60, 330, 480, 700, BIG, "Making a new puzzle...", 0);
            wrapped(60, 330 + 2 * BIG->height, 480, 700, NORMAL,
                    "Hard or large ones can take minutes. Press Back to stop and pick another type.", 0);
            want_clean = 1;
            show();
        }
        if (told && (k = key(0, &mods)) == K_BACK) break;
        if (k == K_STOP) break;
        k = 0;
    }
    close(fd[0]);
    if (k) kill(pid, SIGKILL);
    waitpid(pid, 0, 0);
    if (told) want_clean = 1;
    if (!k) {
        if (!(err = k1_install(me, data, len))) { spot = -1; dirty = 1; *status_text = 0; resize(); }
        else { printf("%s: %s\n", E->id, err); message(E->name, "This puzzle could not be made. Try another type."); k = -1; }
    }
    sfree(data);
    return !k;
}

static int flat[200], n_flat;           /* presets, without submenus */
static struct row flat_rows[200];
static void flatten(struct preset_menu *m, const char *above)
{
    int i;
    for (i = 0; i < m->n_entries && n_flat < 198; i++) {
        if (m->entries[i].submenu) flatten(m->entries[i].submenu, m->entries[i].title);
        else {
            flat[n_flat] = m->entries[i].id;
            flat_rows[n_flat].text = m->entries[i].title;
            flat_rows[n_flat].note = above;
            flat_rows[n_flat++].mark = 0;
        }
    }
}

/* Settings of a custom puzzle, or preferences. Returns 1 when applied. */
static int edit_config(int which, const char *title)
{
    char *t, text[40][80];
    config_item *c = midend_get_config(me, which, &t);
    struct row r[40];
    int n, i, at = 0, done = 0;

    sfree(t);
    for (;;) {
        for (n = i = 0; c[i].type != C_END && n < 39; i++) {
            if (which == CFG_PREFS && c[i].kw && !strcmp(c[i].kw, "one-key-shortcuts")) continue;
            r[n].text = c[i].name; r[n].mark = 0; r[n].note = text[n];
            if (c[i].type == C_STRING) snprintf(text[n], 80, "%.60s", c[i].u.string.sval);
            else if (c[i].type == C_BOOLEAN) strcpy(text[n], c[i].u.boolean.bval ? "yes" : "no");
            else {
                const char *p = c[i].u.choices.choicenames, *q;
                int k = c[i].u.choices.selected;
                char sep = *p++;
                while (k-- > 0 && (q = strchr(p, sep))) p = q + 1;
                q = strchr(p, sep);
                snprintf(text[n], 80, "%.*s", q ? (int)(q - p) : 60, p);
            }
            n++;
        }
        r[n].text = which == CFG_PREFS ? "Save these" : "Make this puzzle"; r[n].note = 0; r[n].mark = 0;
        at = choose(title, "Enter or wheel click changes a line. Back gives up.", r, n + 1, at, 0);
        if (at < 0) break;
        if (at == n) {
            const char *err = midend_set_config(me, which, c);
            if (!err) { done = 1; break; }
            message("Not possible", err);
            continue;
        }
        for (i = 0; c[i].name != r[at].text; i++) ;
        if (c[i].type == C_BOOLEAN) c[i].u.boolean.bval = !c[i].u.boolean.bval;
        else if (c[i].type == C_CHOICES) {
            const char *p = c[i].u.choices.choicenames;
            int k = 0;
            char sep = *p;
            for (; *p; p++) k += *p == sep;
            c[i].u.choices.selected = (c[i].u.choices.selected + 1) % k;
        } else {
            char buf[80];
            snprintf(buf, sizeof buf, "%.60s", c[i].u.string.sval);
            if (ask_line(title, c[i].name, buf, sizeof buf)) { sfree(c[i].u.string.sval); c[i].u.string.sval = dupstr(buf); }
        }
    }
    free_cfg(c);
    return done;
}

static void choose_type(void)
{
    int limit, now, i, k, id;
    struct preset_menu *m = midend_get_presets(me, &limit);
    game_params *old = midend_get_params(me);

    id = midend_which_preset(me);
    n_flat = 0; flatten(m, 0);
    for (now = 0; now < n_flat && flat[now] != id; now++) ;
    for (i = 0; i < n_flat; i++) flat_rows[i].mark = i == now;
    k = n_flat;
    if (E->g->can_configure) { flat_rows[k].text = "Custom..."; flat_rows[k].note = 0; flat_rows[k++].mark = now == n_flat; }
    k = choose("Type of puzzle", "Starts a new puzzle of this type. Back returns.", flat_rows, k, now, 0);
    if (k == n_flat ? edit_config(CFG_SETTINGS, "Custom type") : k >= 0) {
        if (k < n_flat) midend_set_params(me, preset_menu_lookup_by_id(m, flat[k]));
        if (!generate()) midend_set_params(me, old);
    }
    E->g->free_params(old);
}

static void help(void)
{
    int x, y;
    char *s = snewn(strlen(E->rules) + strlen(E->keys) + strlen(E->more) + 900, char);
    sprintf(s, "%s\n\nKeys\n%s\n%s%s\nW A S D or the wheel: move. With Shift, the wheel moves left and right.\n"
            "Previous page: undo. Next page: redo.\n%sSym: menu. Aa: clean the screen. Back: save and return to the list.",
            E->rules, E->keys, E->more, *E->more ? "\n" : "",
            walking(0, &x, &y) ? "Period: step through the places nearest to the cursor.\n" : "");
    read_text(E->name, s);
    sfree(s);
}

/* Returns 1 to leave the puzzle. */
static int game_menu(void)
{
    enum { NEW, TYPE, RESTART, SOLVE, HELP, PREFS, LIST };
    struct row r[8];
    int what[8], n = 0, k;
    config_item *c;
    char *t;
    const char *err;

#define ADD(id, words) (r[n].text = words, r[n].note = 0, r[n].mark = 0, what[n++] = id)
    ADD(NEW, "New puzzle");
    ADD(TYPE, "Type of puzzle: size and difficulty");
    ADD(RESTART, "Restart this puzzle");
    if (E->g->can_solve) ADD(SOLVE, "Show the solution");
    ADD(HELP, "How to play");
    c = midend_get_config(me, CFG_PREFS, &t);
    if (c[0].type != C_END && c[1].type != C_END) ADD(PREFS, "Preferences");
    free_cfg(c); sfree(t);
    ADD(LIST, "Back to the list of puzzles");
    k = choose(E->name, "Back returns to the puzzle.", r, n, 0, 0);
    switch (k < 0 ? -1 : what[k]) {
    case NEW: generate(); break;
    case TYPE: choose_type(); break;
    case RESTART: midend_restart_game(me); k1_finish(me); dirty = 1; break;
    case SOLVE:
        if ((err = midend_solve(me))) message(E->name, err);
        k1_finish(me); dirty = 1;
        break;
    case HELP: help(); break;
    case PREFS:
        if (edit_config(CFG_PREFS, "Preferences")) { write_file(E->id, "cfg", fill_prefs); resize(); }
        k1_no_shortcuts(me);
        break;
    case LIST: return 1;
    }
    return 0;
}

static void press(int button)
{
    midend_process_key(me, 0, 0, button);
    k1_finish(me);
    dirty = 1;
}

static void game_key(int k, int mods)
{
    static const char diag[] = "qezc", pad[] = "7913";
    const char *p;
    int dir = 0, x, y;

    if (k == K_UP || k == K_DOWN) {             /* the wheel: Shift turns it sideways */
        dir = k == K_UP ? (mods & MOD_SHFT ? CURSOR_LEFT : CURSOR_UP) : mods & MOD_SHFT ? CURSOR_RIGHT : CURSOR_DOWN;
        mods &= ~MOD_SHFT;
    } else if (!(E->flags & F_LETTERS && mods & MOD_CTRL))
        dir = k == 'w' ? CURSOR_UP : k == 's' ? CURSOR_DOWN : k == 'a' ? CURSOR_LEFT : k == 'd' ? CURSOR_RIGHT : 0;
    if (walking(k == '.' ? '.' : dir, &x, &y)) {
        if (k == '\n' || k == ' ') {
            midend_process_key(me, x, y, k == ' ' ? RIGHT_BUTTON : LEFT_BUTTON);
            midend_process_key(me, x, y, k == ' ' ? RIGHT_RELEASE : LEFT_RELEASE);
            k1_finish(me); dirty = 1;
        }
        return;
    }
    if (dir) press(dir | mods);
    else if (k == '\n') press(CURSOR_SELECT);
    else if (k == ' ') press(CURSOR_SELECT2);
    else if (E->flags & F_DIAG && k < 128 && (p = strchr(diag, k))) press(MOD_NUM_KEYPAD | pad[p - diag]);
    else if (!strcmp(E->id, "net") && (k == 'l' || k == 'r')) press(k == 'l' ? 's' : 'd');
    else if (!strcmp(E->id, "rect") && k == '\b') press(27);
    else if (k == '/' && mods & MOD_SHFT) help();
    else if (k < 128) press(k);
}

static void play(const struct entry *entry)
{
    FILE *f;
    const char *err = "none";
    float *rgb;
    int n, k, mods;
    long last;

    E = entry;
    write_file("last", "txt", fill_last);
    me = midend_new(NULL, E->g, &k1_drawing, NULL);
    rgb = midend_colours(me, &n);
    set_colours(rgb, n, E->inks);
    sfree(rgb);
    *status_text = 0; spot = -1; dirty = 0; want_clean = 1;
    if ((f = fopen(file_name(E->id, "cfg"), "rb"))) {
        if ((err = midend_load_prefs(me, from_file, f))) printf("%s preferences: %s\n", E->id, err);
        fclose(f);
        err = "none";
    }
    k1_no_shortcuts(me);
    if ((f = fopen(file_name(E->id, "sav"), "rb"))) {
        if ((err = midend_deserialise(me, from_file, f))) printf("%s saved game: %s\n", E->id, err);
        else resize();
        fclose(f);
    }
    if (err && !generate()) {
        /* stopped or failed: offer the types instead, until one works */
        choose_type();
        if (!k1_moves(me)) goto out;
    }
    k1_finish(me);
    last = seconds();
    for (;;) {
        if (!more_keys()) {
            draw_game();
            show();
            k = key(IDLE_SAVE, &mods);
            if (k == K_IDLE) { save_game(); k = next_key(&mods); }
        } else k = next_key(&mods);
        { long now = seconds(), gone = now - last; last = now; if (gone > 0 && gone < IDLE_LEAVE) k1_clock(me, gone); }
        if (k == K_BACK || k == K_STOP) break;
        if (k == K_CLEAN) want_clean = 1;
        else if (k == K_MENU) { if (game_menu()) break; want_clean = 1; last = seconds(); }
        else if (k == K_PREV) press(UI_UNDO);
        else if (k == K_NEXT) press(UI_REDO);
        else game_key(k, mods);
    }
    save_game();
out:
    midend_free(me);
    want_clean = 1;
}

#ifdef SIM
/* "check ID FROM STEP": every STEPth type of a puzzle: make, draw, save, load, solve; time spent on making. */
struct mem { char *p; int n, at; };
static void to_mem(void *v, const void *b, int n) { struct mem *m = v; m->p = sresize(m->p, m->n + n, char); memcpy(m->p + m->n, b, n); m->n += n; }
static bool from_mem(void *v, void *b, int n) { struct mem *m = v; if (m->at + n > m->n) return false; memcpy(b, m->p + m->at, n); m->at += n; return true; }
static long ms(void) { long t[2]; syscall(__NR_gettimeofday, t, 0); return t[0] % 1000000 * 1000 + t[1] / 1000; }
static int check(const char *id, int from, int step)
{
    int i, n, limit, bad = 0;
    float *rgb;

    fb_open_offline();
    for (E = entries; strcmp(E->id, id); E++) ;
    me = midend_new(NULL, E->g, &k1_drawing, NULL);
    rgb = midend_colours(me, &n); set_colours(rgb, n, E->inks); sfree(rgb);
    flatten(midend_get_presets(me, &limit), 0);
    for (i = from; i < n_flat; i += step) {
        struct mem a = { 0 }, b = { 0 };
        long t = ms();
        const char *err;
        char *id1, *id2;
        fflush(stdout);
        midend_set_params(me, preset_menu_lookup_by_id(midend_get_presets(me, &limit), flat[i]));
        alarm(50);                                      /* too slow: stops the program */
        printf("TYPE %s %d \"%s\" ", id, i, flat_rows[i].text); fflush(stdout);
        k1_reseed(me); midend_new_game(me);
        t = ms() - t;
        resize(); draw_game();
        if (!strcmp(id, "mines")) {     /* the mines are laid at the first step */
            long t2 = ms();
            game_key('d', 0); game_key('\n', 0); game_key('\n', 0); draw_game();
            printf("first step %ld ms, ", ms() - t2);
            if (k1_moves(me) != 2 && k1_moves(me) != 3) { printf("NO MOVE "); bad = 1; }
            midend_restart_game(me); k1_finish(me); game_key('\n', 0); draw_game();
        }
        alarm(0);
        id1 = midend_get_game_id(me);
        midend_serialise(me, to_mem, &a);
        err = midend_deserialise(me, from_mem, &a);
        if (err) { printf("LOAD: %s ", err); bad = 1; } else resize();
        id2 = midend_get_game_id(me);
        midend_serialise(me, to_mem, &b);
        if (strcmp(id1, id2) || a.n != b.n || memcmp(a.p, b.p, a.n)) { printf("SAVED GAME DIFFERS "); bad = 1; }
        sfree(id1); sfree(id2); sfree(a.p); sfree(b.p);
        if (W > CANVAS_W || H > CANVAS_H) { printf("TOO LARGE "); bad = 1; }
        if (E->g->can_solve) {
            err = midend_solve(me); k1_finish(me); draw_game();
            if (err) printf("(%s) ", err);
        }
        printf("tile %d, %ld ms\n", midend_tilesize(me), t);
    }
    midend_free(me); fb_close();
    return bad;
}

/* "walk ID FROM STEP": can the walking cursor reach every place? */
#ifdef SIM
static int dist2(int x, int y) { return x * x + y * y; }
#endif
static int walk_check(const char *id, int from, int step)
{
    static const int dirs[4] = { CURSOR_UP, CURSOR_DOWN, CURSOR_LEFT, CURSOR_RIGHT };
    static char seen[20000];
    static int todo[20000], next[4000][4], far[4000], px[4000], py[4000];
    int i, n, limit, bad = 0, x, y;

    if (getenv("OLDWALK")) k1_walk_rows = 0;
    fb_open_offline();
    for (E = entries; strcmp(E->id, id); E++) ;
    me = midend_new(NULL, E->g, &k1_drawing, NULL);
    sfree(midend_colours(me, &n));
    flatten(midend_get_presets(me, &limit), 0);
    for (i = from; i < n_flat; i += step) {
        int a, b, d, total;
        midend_set_params(me, preset_menu_lookup_by_id(midend_get_presets(me, &limit), flat[i]));
        k1_reseed(me); midend_new_game(me); resize();
        spot = -1; memset(seen, 0, sizeof seen);
        if (!walking(0, &x, &y)) continue;
        total = k1_walk_places(k1_state(me), k1_drawstate(me), id);
        todo[0] = spot; seen[spot] = 1;
        for (a = 0, b = 1; a < b; a++) for (d = 0; d < 4; d++) {
            spot = todo[a]; walking(dirs[d], &x, &y);
            if (x < 0 || y < 0 || x > W || y > H) bad = 1;
            if (!seen[spot]) { seen[spot] = 1; todo[b++] = spot; }
        }
        printf("WALK %s \"%s\" %d of %d\n", id, flat_rows[i].text, b, total);
        if (b < total * 9 / 10) bad = 1;
        {   /* how many presses to each of the four nearest places? */
            int from, worst = 0, count = 0, lost = 0, j, k;
            long sum = 0;
            for (a = 0; a < total; a++) {
                spot = a; walking(0, &px[a], &py[a]);
                for (d = 0; d < 4; d++) { spot = a; walking(dirs[d], &x, &y); next[a][d] = spot; }
            }
            for (from = 0; from < total; from++) {
                int near[4] = { -1, -1, -1, -1 };
                for (j = 0; j < total; j++) far[j] = -1;
                far[todo[0] = from] = 0;
                for (a = 0, b = 1; a < b; a++) for (d = 0; d < 4; d++)
                    if (far[next[todo[a]][d]] < 0) { far[next[todo[a]][d]] = far[todo[a]] + 1; todo[b++] = next[todo[a]][d]; }
                for (j = 0; j < total; j++) if (j != from) {
                    int m = j, dj = dist2(px[j] - px[from], py[j] - py[from]);
                    for (k = 0; k < 4; k++)
                        if (near[k] < 0 || dj < dist2(px[near[k]] - px[from], py[near[k]] - py[from])) {
                            int o = near[k]; near[k] = m; m = o;
                            if (m < 0) break;
                            dj = dist2(px[m] - px[from], py[m] - py[from]);
                        }
                }
                for (k = 0; k < 4 && near[k] >= 0; k++) {
                    if (far[near[k]] < 0) { lost++; continue; }
                    sum += far[near[k]]; count++;
                    if (far[near[k]] > worst) worst = far[near[k]];
                }
            }
            printf("PRESSES %s \"%s\" average %.2f worst %d unreachable %d of %d\n", id, flat_rows[i].text, (double)sum / count, worst, lost, count);
            if (sum > 3 * count) bad = 1;
        }
        memset(seen, 0, sizeof seen);           /* the period key reaches the others */
        for (a = b = 0; a < total; a++) { walking('.', &x, &y); if (!seen[spot]) b++; seen[spot] = 1; }
        if (b != total) { printf("STEPS %d of %d\n", b, total); bad = 1; }
    }
    midend_free(me); fb_close();
    return bad;
}
#endif

int main(int argc, char **argv)
{
    static struct row r[64];
    char last[40] = "";
    int i, at = 0;
    FILE *f;
    struct sigaction s;

    setvbuf(stdout, 0, _IOLBF, 0);
    setenv("PUZZLES_SHOW_CURSOR", "y", 1);        /* there is no mouse */
#ifdef SIM
    if (getenv("PZ_IDLE")) { IDLE_SAVE = 1; IDLE_LEAVE = atoi(getenv("PZ_IDLE")); }
    if (argc > 4 && !strcmp(argv[1], "walk")) return walk_check(argv[2], atoi(argv[3]), atoi(argv[4]));
    if (argc > 4 && !strcmp(argv[1], "check")) return check(argv[2], atoi(argv[3]), atoi(argv[4]));
#endif
#ifndef PC
    catch_faults();
#endif
    memset(&s, 0, sizeof s);
    s.sa_handler = on_stop;
    sigaction(SIGTERM, &s, 0);
    sigaction(SIGHUP, &s, 0);
    signal(SIGPIPE, SIG_IGN);
    if (fb_open() || key_open()) return 1;
    if ((f = fopen("save/last.txt", "r"))) { if (fscanf(f, "%39s", last) != 1) *last = 0; fclose(f); }
    for (i = 0; i < n_entries; i++) {
        r[i].text = entries[i].name; r[i].note = entries[i].blurb;
        if (!strcmp(entries[i].id, last)) at = i;
    }
    while (!stopping) {
        for (i = 0; i < n_entries; i++) r[i].mark = !access(file_name(entries[i].id, "sav"), F_OK);
        at = choose("Puzzles", "Wheel or first letter, then click. Square: begun. Back: leave.", r, n_entries, at, 1);
        if (at < 0) break;
        play(entries + at);
    }
    fb_close();
    return 0;
}
