/* Doom on the Kindle 1: e-ink output, keyboard and clock for doomgeneric.
 *
 * Doom draws 320x200 in 256 colours, shown here as 600x450 (4:3, as on a CRT) in
 * pure black and white, since gray doubles the update time.
 *
 * Fast (partial) e-ink updates leave ghosts, and only a slow full refresh removes
 * them. So by default time is turn-based: the game runs while keys are pressed,
 * then freezes and cleans the screen when they stop. */
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/syscall.h>
#include <unistd.h>

#include "doomgeneric.h"
#include "doomkeys.h"
#include "doomstat.h"
#include "doomtype.h"
#include "i_system.h"
#include "i_video.h"
#include "ink.h"
#include "k1fb.h"

#define OUT_W   600
#define OUT_H   450
#define OUT_Y   40
#define IDLE_MS (15 * 60 * 1000)

int  kbd_open(void);            /* kernel.c */
int  kbd_read(unsigned char *c);

static unsigned char level[256];            /* palette index -> darkness 0..64 */
static unsigned short src_x[OUT_W];
static unsigned char last[FB_STRIDE * OUT_H];
static int frame, updates;
static long start_ms, update_ms, last_key_ms;
static volatile int stop;
static uint32_t frozen_ms;              /* time that Doom is not told about */
static int held;                        /* number of keys down */
static int event_frame;                 /* frame of the last key event */
static int peeked = -1;                 /* byte read while frozen */
static int dirty;                       /* partial updates since a full one */
static int full = 1;                    /* the next update should be a full one */

/* Can be changed while playing: */
static int bold = 1;                    /* P: ink style, or gray dots */
static int turns = 1;                   /* T: turn-based, or real time */
static int clean;                       /* R: when to refresh, see clean_name */
static const char *const clean_name[] = {
    "when you stop", "every 6 frames", "every frame", "only with AA" };

extern struct menu_s *currentMenu;      /* m_menu.c */
extern int messageToPrint;
extern gameaction_t gameaction;         /* g_game.c */
extern boolean inhelpscreens;
extern int saveStringEnter;              /* m_menu.c: typing a save name */

static const unsigned char bayer[8][8] = {
    {  0, 32,  8, 40,  2, 34, 10, 42 }, { 48, 16, 56, 24, 50, 18, 58, 26 },
    { 12, 44,  4, 36, 14, 46,  6, 38 }, { 60, 28, 52, 20, 62, 30, 54, 22 },
    {  3, 35, 11, 43,  1, 33,  9, 41 }, { 51, 19, 59, 27, 49, 17, 57, 25 },
    { 15, 47,  7, 39, 13, 45,  5, 37 }, { 63, 31, 55, 23, 61, 29, 53, 21 } };

/* Direct syscalls: libc's time functions need a newer kernel. */
static uint32_t real_ms(void)
{
    long tv[2] = { 0, 0 };
    syscall(__NR_gettimeofday, tv, 0);
    return (uint32_t)tv[0] * 1000u + tv[1] / 1000;
}

uint32_t DG_GetTicksMs(void) { return real_ms() - frozen_ms; }

void DG_SleepMs(uint32_t ms)
{
    long ts[2];
    ts[0] = ms / 1000;
    ts[1] = (ms % 1000) * 1000000L;
    syscall(__NR_nanosleep, ts, 0);
}

static void on_term(int sig) { (void)sig; stop = 1; }

static void finish(void)
{
    long ms = real_ms() - start_ms;
    if (updates)
        printf("%d frames, %d screen updates in %ld s. Per update: "
               "%ld ms for the screen, %ld ms for everything else; "
               "frozen for %u s\n",
               frame, updates, ms / 1000, update_ms / updates,
               (ms - (long)frozen_ms - update_ms) / updates,
               (unsigned)(frozen_ms / 1000));
    fflush(stdout);
    fb_close();
}

static void leave(void) { exit(0); }    /* in case nothing in Doom exits */

static void show_settings(void)
{
    char s[160];

    snprintf(s, sizeof s, "P  picture:  %s\nT  time:     %s\nR  refresh:  %s\n"
             "AA refresh now",
             bold ? "bold" : "gray dots", turns ? "stops when you do" : "real time",
             clean_name[clean]);
    fb_rect(40, 680, 560, 64, WHITE);
    fb_text(40, 680, 2, BLACK, s);
}

void DG_Init(void)
{
    int x;

    for (x = 0; x < OUT_W; x++) src_x[x] = x * 320 / OUT_W;
    if (fb_open() < 0 || kbd_open() < 0) exit(1);
    atexit(finish);
    /* Registered first, so it runs last: after Doom has saved its settings. */
    I_AtExit(leave, false);
    /* Ctrl-C during an update could jam the display controller. */
    signal(SIGINT, SIG_IGN);
    signal(SIGTERM, on_term);

    fb_clear(WHITE);
    fb_text(216, 8, 3, BLACK, "D O O M");
    fb_text(40, 500, 2, BLACK,
            "W S      walk\n"
            "A D      turn\n"
            "Q E      step left / right\n"
            "Space    fire  (or Next page)\n"
            "Enter    open doors, choose\n"
            "Shift    run (hold)\n"
            "1 to 7   weapon      M   map\n"
            "Period   wait (hold)\n"
            "Back     menu, quit\n"
            "Alt      hold to type letters");
    fb_text(40, 780, 2, BLACK, "Loading...");
    fb_update(1);
    fb_rect(40, 780, 200, 16, WHITE);
    show_settings();
    start_ms = last_key_ms = real_ms();
}

static void new_palette(void)
{
    static unsigned char tone[256], rgb[256][3];
    int i;

    for (i = 0; i < 256; i++) {
        /* luminance 0..255, then brighten: Doom is dark and paper isn't a CRT */
        int v = (colors[i].r * 77 + colors[i].g * 150 + colors[i].b * 29) >> 8;
        int inv, gb = colors[i].g > colors[i].b ? colors[i].g : colors[i].b;
        /* Red text would vanish against gray, so strong reds are made bright. */
        if (colors[i].r > gb) v += (colors[i].r - gb) * 6 / 10;
        if (v > 255) v = 255;
        inv = 255 - v;
        v = 255 - inv * inv / 255;          /* lifts shadows, keeps black and white */
        tone[i] = v;
        level[i] = 64 - (v * 64 + 127) / 255;
    }
    for (i = 0; i < 256; i++) {
        rgb[i][0] = colors[i].r; rgb[i][1] = colors[i].g; rgb[i][2] = colors[i].b;
    }
    ink_palette(rgb, tone);
    palette_changed = false;
}

/* Runs a full refresh; twice removes more, first showing the negative. */
static void refresh(int times)
{
    uint32_t t0 = real_ms();
    int i;

    if (times > 1) {
        for (i = 0; i < FB_STRIDE * OUT_H; i++) fb[OUT_Y * FB_STRIDE + i] ^= 0xff;
        fb_update(1);
        for (i = 0; i < FB_STRIDE * OUT_H; i++) fb[OUT_Y * FB_STRIDE + i] ^= 0xff;
        updates++;
    }
    fb_update(1);
    updates++;
    update_ms += real_ms() - t0;
    dirty = 0;
}

static void check_quit(void)
{
    if (stop) I_Quit();
    if (real_ms() - last_key_ms > IDLE_MS) {
        printf("no keys for 15 minutes, quitting\n");
        I_Quit();
    }
}

/* If nothing is being pressed, stop time until something is. */
static void maybe_freeze(void)
{
    int in_level = gamestate == GS_LEVEL && !menuactive;
    uint32_t t0 = real_ms(), cleaning = 0;
    unsigned char c;

    if (held || peeked >= 0 || gameaction != ga_nothing) return;
    if (gamestate != GS_LEVEL && gamestate != GS_DEMOSCREEN && !menuactive) return;
    if (in_level && !turns) return;
    /* Let what was started finish: under half a second of game time. */
    if (frame < event_frame + (menuactive ? 1 : 2)) return;

    while (kbd_read(&c) != 1) {
        if (in_level && clean != 3 && dirty && real_ms() - t0 > 500) {
            uint32_t t1 = real_ms();
            refresh(1);
            cleaning += real_ms() - t1;
        }
        check_quit();
        DG_SleepMs(15);
    }
    peeked = c;
    frozen_ms += real_ms() - t0;
    update_ms -= cleaning;      /* already counted as frozen */
}

static void convert_dots(int y, unsigned char *out)
{
    const unsigned char *src = DG_ScreenBuffer + (y * 200 / OUT_H) * 320;
    const unsigned char *b = bayer[y & 7];
    const unsigned short *sx = src_x;
    int x;

    for (x = 0; x < FB_STRIDE; x++, sx += 4) {
        const unsigned char *t = b + ((x & 1) << 2);
        unsigned v = 0;
        if (level[src[sx[0]]] > t[0]) v |= 0xc0;
        if (level[src[sx[1]]] > t[1]) v |= 0x30;
        if (level[src[sx[2]]] > t[2]) v |= 0x0c;
        if (level[src[sx[3]]] > t[3]) v |= 0x03;
        out[x] = v;
    }
}

static void convert_ink(int y, unsigned char *out)
{
    const unsigned char *src = ink_out + (y * 200 / OUT_H) * 320;
    const unsigned short *sx = src_x;
    int x;

    for (x = 0; x < FB_STRIDE; x++, sx += 4)
        out[x] = (src[sx[0]] * 0xc0) | (src[sx[1]] * 0x30) |
                 (src[sx[2]] * 0x0c) | (src[sx[3]] * 0x03);
}

void DG_DrawFrame(void)
{
    static int last_look = -1;
    static struct menu_s *last_menu;
    int y, top = OUT_H, bottom = -1, look, style;
    struct menu_s *menu = menuactive ? currentMenu : 0;
    unsigned char *out = fb + OUT_Y * FB_STRIDE, *old = last;
    uint32_t t0;

    frame++;
    check_quit();
    if (palette_changed) new_palette();

    if (menuactive && !inhelpscreens) style = STYLE_MENU;
    else if (gamestate == GS_LEVEL && bold && !inhelpscreens)
        style = automapactive ? STYLE_MAP : STYLE_INK;
    else style = STYLE_DITHER;

    /* A different kind of screen (menu, map, level...) starts out clean. */
    look = gamestate * 64 + style * 8 + automapactive * 4 + (messageToPrint != 0) * 2 +
           (inhelpscreens != 0);
    if (look != last_look || menu != last_menu) full = 1;
    last_look = look;
    last_menu = menu;

    if (style != STYLE_DITHER) ink_render(style);
    for (y = 0; y < OUT_H; y++, out += FB_STRIDE, old += FB_STRIDE) {
        if (style == STYLE_DITHER) convert_dots(y, out);
        else convert_ink(y, out);
        if (memcmp(out, old, FB_STRIDE)) {
            memcpy(old, out, FB_STRIDE);
            if (y < top) top = y;
            bottom = y;
        }
    }
    if (full || (bottom >= 0 && gamestate == GS_LEVEL && !menuactive &&
                 (clean == 2 || (clean == 1 && dirty >= 5)))) {
        refresh(1);
        full = 0;
    } else if (bottom >= 0) {
        t0 = real_ms();
        fb_update_rect(0, OUT_Y + top, OUT_W, bottom - top + 1);
        update_ms += real_ms() - t0;
        updates++;
        dirty++;
    } else DG_SleepMs(20);          /* nothing changed: don't hog the CPU */
    maybe_freeze();
}

static unsigned char translate(int code, int letters)
{
    static const char row1[] = "1234567890", row2[] = "qwertyuiop",
                      row3[] = "asdfghjkl", row4[] = "zxcvbnm";
    if (letters) goto plain;
    switch (code) {
    case 17:  return KEY_UPARROW;       /* W */
    case 31:  return KEY_DOWNARROW;     /* S */
    case 30:  return KEY_LEFTARROW;     /* A */
    case 32:  return KEY_RIGHTARROW;    /* D */
    case 16:  return KEY_STRAFE_L;      /* Q */
    case 18:  return KEY_STRAFE_R;      /* E */
    case 57:  return KEY_FIRE;          /* Space */
    case 124:                           /* Next page, right */
    case 104: return KEY_FIRE;          /* Next page, left */
    case 28:  return KEY_ENTER;
    case 14:  return KEY_BACKSPACE;
    case 42:  return KEY_RSHIFT;
    case 50:  return KEY_TAB;           /* M: automap */
    case 91:  return KEY_ESCAPE;        /* Back */
    }
plain:
    if (code == 57) return ' ';
    if (code == 28) return KEY_ENTER;
    if (code == 14) return KEY_BACKSPACE;
    if (code == 91) return KEY_ESCAPE;
    if (code >= 2 && code <= 11) return row1[code - 2];
    if (code >= 16 && code <= 25) return row2[code - 16];
    if (code >= 30 && code <= 38) return row3[code - 30];
    if (code >= 44 && code <= 50) return row4[code - 44];
    return 0;
}

/* A quick tap can be pressed and released within one slow frame, and Doom would
 * never see it. So a release waits until the key has been down for a whole
 * frame. Enter doubles as "use": Doom gets both keys, one after the other. */
int DG_GetKey(int *pressed, unsigned char *doomkey)
{
    static int waiting = -1;            /* release event held back */
    static int pending_key, pending_down;
    static int down_frame[128];
    static unsigned char is_down[128];
    static unsigned char sent[128];     /* what each held key was reported as */
    unsigned char c;

    if (pending_key) {
        *doomkey = pending_key;
        *pressed = pending_down;
        pending_key = 0;
        return 1;
    }
    for (;;) {
        int code, down;

        if (waiting >= 0) {
            c = waiting;
        } else {
            if (peeked >= 0) { c = peeked; peeked = -1; }
            else if (kbd_read(&c) != 1) return 0;
            last_key_ms = real_ms();
        }
        code = c & 127;
        down = !(c & 128);
        if (!down && is_down[code] && frame <= down_frame[code]) {
            waiting = c;
            return 0;
        }
        waiting = -1;
        if (down == is_down[code]) continue;    /* key repeat or stray release */
        is_down[code] = down;
        down_frame[code] = frame;
        event_frame = frame;
        held += down ? 1 : -1;
        if (code == 90) {                       /* AA */
            if (down) refresh(2);
            continue;
        }
        if (!saveStringEnter && !is_down[56] && !messageToPrint &&
            (code == 25 || code == 20 || code == 19)) {
            if (!down) continue;
            if (code == 25) bold = !bold;       /* P */
            if (code == 20) turns = !turns;     /* T */
            if (code == 19) clean = (clean + 1) % 4;    /* R */
            show_settings();
            full = 1;
            continue;
        }
        if (down) sent[code] = translate(code, saveStringEnter || is_down[56]);
        *doomkey = sent[code];
        if (!*doomkey) continue;
        if (code == 28) {
            pending_key = KEY_USE;
            pending_down = down;
        }
        *pressed = down;
        return 1;
    }
}

void DG_SetWindowTitle(const char *title) { (void)title; }

int main(int argc, char **argv)
{
    static char *args[32];
    int i, n = 0;

    catch_faults();
    args[n++] = argv[0];
    args[n++] = "-nogui";               /* no desktop error dialogs */
    for (i = 1; i < argc && n < 29; i++) args[n++] = argv[i];
    for (i = 1; i < argc; i++) if (!strcmp(argv[i], "-iwad")) break;
    if (i >= argc) { args[n++] = "-iwad"; args[n++] = "doom1.wad"; }
    doomgeneric_Create(n, args);
    for (;;) doomgeneric_Tick();
}
