/* A terminal for the Kindle 1: runs a shell on a pseudo-terminal, shows it on the e-ink screen.
 *   term [FOLDER [SHELL]]
 * vt.c keeps the text. compose() works out what each character cell should show, paint() draws the
 * rows that changed, show() sends the changed area to the e-ink, as rarely as possible. */
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>
#include "k1fb.h"
#include "k1key.h"
#include "k1text.h"
#include "vt.h"

#define QUIET 40            /* ms without output before it is shown */
#define LONGEST 1000        /* ms, for a program that never stops printing */
#define FLASH 400           /* ms: an inverted screen that is gone sooner was a "beep" */
#define PAUSE 2000          /* ms after typing before the cursor comes back: each place it was leaves a ghost */
/* A full refresh is needed when much black turns white. Counted in bytes (4 pixels); a character is about 20. */
#define ERASED_AT_ONCE 3000
#define ERASED_IN_ALL 8000

extern const struct font small_font[2];     /* 7 pixels wide, made for NetHack's map */

enum { SIZES = 4 };
static int size = 2;
static const struct font *F[2];             /* regular, bold */
static int CW, LH, ox, oy;

static int kfd = -1, pty = -1;
static pid_t shell;

static long now(void)       /* raw calls: see "Library traps" in docs/screen-and-keys.md */
{
    long tv[2];
    syscall(__NR_gettimeofday, tv, 0);
    return (tv[0] & 0xfffff) * 1000 + tv[1] / 1000;
}
static long since(long t) { long d = now() - t; return d < 0 ? LONGEST * 10 : d; }

/* ------------------------------------------------------------------ screen */

static struct cell want[VT_ROWS][VT_COLS], drawn[VT_ROWS][VT_COLS];
static int cur_x, cur_y, drawn_x = -1, drawn_y = -1;       /* cursor; -1 = not visible */
static unsigned char shown[FB_SIZE];
static int erased, repaint = 1, flash = 1;

static long view;           /* first line on the screen; can be further than vt.top, leaving room below */
static long old_end;        /* last line in use when the screen was last updated */
static long mark = -1;      /* line where Enter was last pressed */
static long look = -1;      /* first line while looking back, or -1 */
static const char *const *panel; static int panel_n;
static int typing;          /* hide the cursor */
static int beep;            /* show a note in the corner until the next key */

/* Scrolling line by line would redraw everything for each line. Instead, jump and leave empty space. */
static void move_view(int streaming)
{
    int rows = vt.rows;
    long end = vt_end(), grown = end - old_end;

    if (vt.alt) { vt.touched = 0x7fffffff; return; }
    if (vt.touched < view || vt.top + vt.cy < view) view = vt.top;
    if (end > view + rows - 1) {
        if (mark >= vt.top && end - mark < rows)        /* command at the top, all its output below */
            view = mark < end - rows * 2 / 5 ? mark : end - rows * 2 / 5;
        else if (streaming || grown <= rows / 3)        /* more will follow */
            view = end - rows * 2 / 5;
        else
            view = vt.top;
    }
    if (view < vt.top) view = vt.top;
    old_end = end; vt.touched = 0x7fffffff;
}

static void words(int y, int at, const char *s)
{
    int x;
    for (x = 0; x < vt.cols; x++) {
        want[y][x].ch = *s ? (unsigned char)*s++ : ' ';
        want[y][x].at = at;
    }
}

static void compose(void)
{
    int y, x, rows = vt.rows, from;
    long n;

    cur_x = cur_y = -1;
    for (y = 0; y < rows; y++) {
        const struct line *l = 0;
        if (look >= 0 && !y) { words(0, A_REV, look <= vt.first ? " Earlier text (the start)" : " Earlier text"); continue; }
        if (look >= 0) { n = look + y - 1; if (n < vt.top + rows) l = vt_line(n); }
        else if (vt.alt) l = vt_row(y);
        else { n = view + y; if (n < vt.top + rows) l = vt_line(n); }
        if (l) memcpy(want[y], l->c, vt.cols * sizeof(struct cell)); else words(y, 0, "");
    }
    if (look < 0 && !panel && vt.cursor && !typing) {
        cur_x = vt.cx;
        cur_y = vt.alt ? vt.cy : vt.top + vt.cy - view;
    }
    if (beep && look < 0)
        for (x = 0; x < 6; x++) { want[0][vt.cols - 6 + x].ch = " beep "[x]; want[0][vt.cols - 6 + x].at = A_REV; }
    if (panel) {
        y = vt.alt ? vt.cy : vt.top + vt.cy - view;
        from = y < rows / 2 ? rows - panel_n - 1 : 0;       /* away from the cursor */
        words(from, A_REV, panel[0]);
        for (y = 1; y < panel_n; y++) words(from + y, 0, panel[y]);
        for (x = 0; x < vt.cols; x++) want[from + panel_n][x].ch = from ? ' ' : 0x2500, want[from + panel_n][x].at = 0;
    }
}

static int line_part(int x, int y, int c)       /* lines of boxes; the fonts don't have them */
{
    static const struct { unsigned short c; unsigned char arms; } box[] = {     /* 1 left 2 right 4 up 8 down */
        {0x2500,3}, {0x2501,3}, {0x2502,12}, {0x2503,12}, {0x250c,10}, {0x2510,9}, {0x2514,6}, {0x2518,5},
        {0x251c,14}, {0x2524,13}, {0x252c,11}, {0x2534,7}, {0x253c,15}, {0x2550,3}, {0x2551,12}, {0x2554,10},
        {0x2557,9}, {0x255a,6}, {0x255d,5} };
    unsigned i;
    int mx = x + CW / 2, my = y + LH / 2;
    if (c == 0x2588) { fb_rect(x, y, CW, LH, BLACK); return 1; }
    if (c == 0x2591 || c == 0x2592 || c == 0x2593) {
        for (i = 0; i < (unsigned)(CW * LH / 4); i++) fb_pixel(x + i % (CW / 2) * 2, y + i / (CW / 2) * 2, BLACK);
        return 1;
    }
    for (i = 0; i < sizeof box / sizeof *box; i++) if (box[i].c == c) {
        if (box[i].arms & 1) fb_rect(x, my, CW / 2 + 2, 2, BLACK);
        if (box[i].arms & 2) fb_rect(mx, my, x + CW - mx, 2, BLACK);
        if (box[i].arms & 4) fb_rect(mx, y, 2, LH / 2 + 2, BLACK);
        if (box[i].arms & 8) fb_rect(mx, my, 2, y + LH - my, BLACK);
        return 1;
    }
    return 0;
}

static void paint(void)
{
    int y, x;

    if (repaint) fb_clear(WHITE);
    for (y = 0; y < vt.rows; y++) {
        int py = oy + y * LH;
        /* the cursor may be drawn over the row, so removing it means drawing the row again */
        int moved = y == drawn_y && (cur_y != drawn_y || cur_x != drawn_x);
        if (repaint || moved || memcmp(want[y], drawn[y], vt.cols * sizeof(struct cell))) {
            memset(fb + py * FB_STRIDE, 0, LH * FB_STRIDE);
            for (x = 0; x < vt.cols; x++) {
                struct cell *c = &want[y][x];
                int px = ox + x * CW, inv = !(c->at & A_REV) != !(c->at & A_BACK);
                if (inv) fb_rect(px, py, CW, LH, BLACK);
                if (c->ch != ' ' && !line_part(px, py, c->ch))
                    text_char(px, py, F[c->at & A_BOLD ? 1 : 0], inv ? WHITE : BLACK, c->ch);
                if (c->at & A_UNDER) fb_rect(px, py + LH - 2, CW, 1, inv ? WHITE : BLACK);
            }
            memcpy(drawn[y], want[y], vt.cols * sizeof(struct cell));
        }
        if (y == cur_y) fb_rect(ox + cur_x * CW, py + 1, 2, LH - 2, BLACK);
    }
    drawn_x = cur_x; drawn_y = cur_y;
    repaint = 0;
}

static void show(int clean)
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
    if (y0 < 0 && !clean) return;
    erased += gone;
    if (clean || gone > ERASED_AT_ONCE || erased > ERASED_IN_ALL) {
        erased = 0;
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

static void refresh(int streaming)
{
    move_view(streaming);
    compose();
    paint();
    show(flash);
    flash = 0;
}

#ifdef SIM      /* what the tests look at, once nothing is happening any more */
static void dump(void)
{
    static int count;
    FILE *f = fopen("state.new", "w");
    int x, y, n;
    if (!f) return;
    fprintf(f, "%d cols %d rows %d cursor %d %d view %ld top %ld end %ld alt %d erased %d\n", ++count, vt.cols, vt.rows,
        cur_x, cur_y, view, vt.top, vt_end(), vt.alt, erased);
    for (y = 0; y < vt.rows; y++) {
        for (n = vt.cols; n && drawn[y][n - 1].ch == ' '; n--) ;
        for (x = 0; x < n; x++) fputc(drawn[y][x].ch < 256 ? drawn[y][x].ch : '#', f);
        fputc('\n', f);
    }
    fclose(f);
    unlink("state"); if (link("state.new", "state")) perror("state"); unlink("state.new");
}
#endif

/* ------------------------------------------------------- pseudo-terminal */

static void send_text(const char *s)
{
    int n = strlen(s);
    if (pty >= 0 && write(pty, s, n) != n) fprintf(stderr, "input lost: %s\n", strerror(errno));
}
void vt_reply(const char *s) { send_text(s); }

static void tell_size(void)
{
    struct winsize w;
    w.ws_row = vt.rows; w.ws_col = vt.cols; w.ws_xpixel = w.ws_ypixel = 0;
    if (pty >= 0 && ioctl(pty, TIOCSWINSZ, &w)) perror("window size");
}

static void use_size(int s)
{
    size = s;
    F[0] = s ? &text_fonts[s - 1][TEXT_FIXED] : &small_font[0];
    F[1] = s ? &text_fonts[s - 1][TEXT_FIXED | TEXT_BOLD] : &small_font[1];
    CW = F[0]->cell; LH = F[0]->height;
}
static int columns(void) { return (FB_W - 8) / CW; }
static int lines(void) { return (FB_H - 8) / LH; }
static void centre(void) { ox = (FB_W - vt.cols * CW) / 2; oy = (FB_H - vt.rows * LH) / 2; repaint = 1; }

/* Start the shell. Returns what failed, or 0. */
static const char *start_shell(const char *folder, const char *program)
{
    char name[32];
    int n, i, slave, lock = 0;
    struct termios t;

    if ((pty = open("/dev/ptmx", O_RDWR | O_NOCTTY)) < 0) return "/dev/ptmx";
    if (ioctl(pty, TIOCGPTN, &n)) return "TIOCGPTN";
    if (ioctl(pty, TIOCSPTLCK, &lock)) return "TIOCSPTLCK";
    sprintf(name, "/dev/pts/%d", n);
    if ((slave = open(name, O_RDWR | O_NOCTTY)) < 0) return "/dev/pts";
    if (tcgetattr(slave, &t)) return "tcgetattr";
    t.c_iflag = ICRNL | IXON;
    t.c_oflag = OPOST | ONLCR;
    t.c_lflag = ISIG | ICANON | IEXTEN | ECHO | ECHOE | ECHOK | ECHOCTL | ECHOKE;
    t.c_cc[VERASE] = 127; t.c_cc[VINTR] = 3; t.c_cc[VQUIT] = 28; t.c_cc[VKILL] = 21; t.c_cc[VEOF] = 4;
    t.c_cc[VSUSP] = 26; t.c_cc[VSTART] = 17; t.c_cc[VSTOP] = 19; t.c_cc[VWERASE] = 23;
    t.c_cc[VMIN] = 1; t.c_cc[VTIME] = 0;
    if (tcsetattr(slave, TCSANOW, &t)) return "tcsetattr";
    tell_size();
    fcntl(pty, F_SETFL, O_NONBLOCK);
    fflush(stdout);
    if ((shell = fork()) < 0) return "fork";
    if (!shell) {
        char *av[3] = { (char *)"sh", (char *)"-i", 0 };
        static const int sigs[] = { SIGINT, SIGQUIT, SIGTSTP, SIGTTIN, SIGTTOU, SIGPIPE, SIGCHLD, SIGHUP, SIGTERM };
        for (i = 0; i < (int)(sizeof sigs / sizeof *sigs); i++) signal(sigs[i], SIG_DFL);
        setsid();
        ioctl(slave, TIOCSCTTY, 0);
        for (i = 0; i < 3; i++) dup2(slave, i);
        for (i = 3; i < 64; i++) close(i);
        if (chdir(folder) && chdir("/")) _exit(126);
        execv(program, av);
        perror(program);
        _exit(127);
    }
    close(slave);
    return 0;
}

/* The command in front, as it was typed, if it isn't the shell itself. */
static int busy(char *name, int max)
{
    char path[40];
    int fg = 0, fd, n, i;

    if (pty < 0 || ioctl(pty, TIOCGPGRP, &fg) || fg <= 0 || fg == shell) return 0;
    strcpy(name, "a program");
    sprintf(path, "/proc/%d/cmdline", fg);      /* the words, each ending in a 0 byte */
    if ((fd = open(path, O_RDONLY)) >= 0) {
        n = read(fd, name, max);
        close(fd);
        if (n <= 0) { strcpy(name, "a program"); return 1; }
        if (n == max && name[n - 1]) memcpy(name + n - 3, "...", 3);
        else while (n && !name[n - 1]) n--;
        name[n] = 0;
        for (i = 0; i < n; i++) if ((unsigned char)name[i] < 32) name[i] = ' ';
    }
    return 1;
}

/* ------------------------------------------------------------------- sound */

/* 0.12 s of 1 kHz, the way Amazon's MP3 player does it (OSS, 16 bits, stereo). The volume is the Kindle's own. */
static const char *play_beep(void)
{
    enum { RATE = 44100, TONE = RATE * 12 / 100, ALL = TONE + RATE / 20, FADE = RATE / 200 };
    static short s[ALL * 2];
    int fd, i, v, a = 0, b = 1704 << 8, bits = 16, stereo = 1, rate = RATE;     /* 1704 = 12000 * sin(w) */

    for (i = 0; i < TONE; i++) {        /* sine: next = 2 cos(w) * this - last; the rest stays silent */
        v = (int)(((long long)b * 32436 >> 14) - a); a = b; b = v;
        v = a >> 8;
        if (i < FADE) v = v * i / FADE;
        if (i > TONE - FADE) v = v * (TONE - i) / FADE;
        s[2 * i] = s[2 * i + 1] = v;
    }
    alarm(4);                           /* never hang on the sound driver */
    if ((fd = open("/dev/sound/dsp", O_WRONLY | O_NONBLOCK)) < 0) return "/dev/sound/dsp";
    fcntl(fd, F_SETFL, 0);
    if (ioctl(fd, 0xC0045005, &bits) < 0) return "sample format";       /* SNDCTL_DSP_SETFMT */
    if (ioctl(fd, 0xC0045003, &stereo) < 0) return "stereo";
    if (ioctl(fd, 0xC0045002, &rate) < 0) return "sample rate";
    if (write(fd, s, sizeof s) != sizeof s) return "write";
    if (ioctl(fd, 0x5001, 0) < 0) return "sync";                        /* wait until it has been played */
    close(fd);
    return 0;
}

/* In a process of its own, so that keys and screen don't have to wait. */
static void start_beep(void)
{
    static pid_t player;
    static int off = -1;
    const char *bad;

    if (off < 0) off = getenv("BEEP") && !strcmp(getenv("BEEP"), "off");
    if (off || (player > 0 && waitpid(player, 0, WNOHANG) == 0)) return;        /* one at a time */
    fflush(stdout);
    if ((player = fork())) return;
    close(pty); close(kfd);
    if ((bad = play_beep())) fprintf(stderr, "beep: %s: %s\n", bad, strerror(errno));
    _exit(0);
}

/* ---------------------------------------------------------------- keyboard */

enum { K_LEFT = 0x100, K_UP, K_DOWN, K_RIGHT, K_PREV, K_NEXT, K_SYM, K_SIZE, K_CLEAN, K_BACK, K_NONE };

static const char *const sym_panel[] = {
    " Sym, then a key. Any other key closes this.",
    " Q ?  W !  E '  R \"  T ,  Y ;  U :  I -  O (  P )",
    " A &  S *  D +  F =  G #  H $  J %  K /  L _",
    " Z <  X >  C [  V ]  B \\  N ~  M ^",
    " 5 |  6 {  7 }  8 `  9 Tab  0 Esc",
    " 1 left  2 up  3 down  4 right",
    "",
    " Alt + letter  Ctrl: Alt + C stops a program",
    " Alt + space  Tab          Alt + 1  Esc",
    " Alt + .  -      Alt + /  |      Alt + @  '",
    " Shift + .  ,    Shift + /  ?    Shift + @  \"",
    " Wheel  earlier commands   Alt + wheel  sideways",
    " Page buttons  look back   Shift + Bksp  no line",
    " Aa  letter size           Shift + Aa  clean",
    " Back  leave" };
#define COUNT(a) ((int)(sizeof(a) / sizeof *(a)))

static int symbol(int c)
{
    static const char in[] = "qwertyuiopasdfghjklzxcvbnm567890", out[] = "?!'\",;:-()&*+=#$%/_<>[]\\~^|{}`\t\033";
    const char *p;
    if (c >= '1' && c <= '4') return K_LEFT + c - '1';
    p = c > 0 && c < 128 ? strchr(in, c) : 0;
    return p ? out[p - in] : 0;
}

static int shifted(int c)
{
    static const char in[] = "1234567890./@", out[] = "!@#$%^&*(),?\"";
    const char *p = strchr(in, c);
    return p ? out[p - in] : c >= 'a' && c <= 'z' ? c - 32 : c;
}

static int with_alt(int c)
{
    if (c >= 'a' && c <= 'z') return c - 'a' + 1;
    switch (c) {
    case ' ': return 9;
    case '1': return 27;
    case '.': return '-';
    case '/': return '|';
    case '@': return '\'';
    }
    return 0;
}

/* One keyboard event to a character or K_ code; 0 = nothing yet. Shift and Alt can be held, or tapped first. */
static int translate(int e)
{
    static int shift, alt, used;    /* 0 up, 1 down, 2 tapped: applies to the next key */
    int c = e & 127, s, a;

    if (c == KEY_SHIFT || c == KEY_ALT) {
        int *m = c == KEY_SHIFT ? &shift : &alt;
        if (e < 128) { if (*m != 1) used = 0; *m = *m == 2 ? 0 : 1; }
        else if (*m == 1) *m = used ? 0 : 2;
        return 0;
    }
    if (e >= 128) return 0;
    s = shift; a = alt; used = 1;
    if (shift == 2) shift = 0;
    if (alt == 2) alt = 0;
    switch (c) {
    case KEY_ENTER: case KEY_WHEEL_CLICK: return '\r';
    case KEY_BKSP: return s ? 21 : a ? 23 : 127;        /* Ctrl+U, Ctrl+W */
    case KEY_BACK: case KEY_HOME: return K_BACK;
    case KEY_FONT: return s || a ? K_CLEAN : K_SIZE;
    case KEY_SYM: return K_SYM;
    case KEY_PREV: return K_PREV;
    case KEY_NEXT_LEFT: case KEY_NEXT_RIGHT: return K_NEXT;
    case KEY_WHEEL_UP: return s || a ? K_LEFT : K_UP;
    case KEY_WHEEL_DOWN: return s || a ? K_RIGHT : K_DOWN;
    }
    c = key_char(c);
    if (!c) return K_NONE;
    if (a) c = with_alt(c); else if (s) c = shifted(c);
    return c ? c : K_NONE;
}

static void send_key(int k)
{
    char s[8];
    if (k >= K_LEFT && k <= K_RIGHT) sprintf(s, "\033%c%c", vt.appkeys ? 'O' : '[', "DABC"[k - K_LEFT]);
    else { s[0] = k; s[1] = 0; }
    typing = (k >= 32 && k < 256) || k == 23;
    if (k == '\r') mark = vt.top + vt.cy;
    send_text(s);
}

static enum { NORMAL, SYMBOLS, LEAVING } asking;

/* Returns 1 to leave the terminal. */
static int press(int k)
{
    static char title[60];
    static const char *question[2] = { title, " Y  stop it and leave     any other key  go on" };
    static long last_back; static int backs;
    char name[33];              /* fits beside "Still running" with the largest letters */

    beep = 0;
    if (k == K_BACK) {                                  /* the button can bounce */
        int again = backs++ && since(last_back) < 300;
        last_back = now();
        if (again) return 0;
    }
    if (asking) {
        int was = asking;
        asking = NORMAL; panel = 0;
        if (was == LEAVING) {
            if (k == 'y' || k == 'Y') return 1;
            flash = 1;                                  /* or a ghost of the question stays */
        } else if ((k = symbol(k)))
            send_key(k);
        return 0;
    }
    if (look >= 0 || (k == K_PREV && !vt.alt)) {
        int step = vt.rows - 2;
        if (k == K_PREV) {
            if (look < 0 && view <= vt.first) return 0;
            look = (look < 0 ? view : look) - step;
            if (look < vt.first) look = vt.first;
            return 0;
        }
        if (k == K_NEXT && look + step < view) { look += step; return 0; }
        look = -1;
        if (k == K_NEXT || k == K_BACK) return 0;
    }
    switch (k) {
    case K_NONE: break;
    case K_PREV: send_text("\033[5~"); break;           /* only while a program has the second screen */
    case K_NEXT: if (vt.alt) send_text("\033[6~"); break;
    case K_CLEAN: flash = 1; break;
    case K_SYM: asking = SYMBOLS; panel = sym_panel; panel_n = COUNT(sym_panel); break;
    case K_SIZE: {
        FILE *f;
        use_size((size + 1) % SIZES);
        vt_resize(columns(), lines());
        centre(); tell_size();
        view = vt.top; old_end = vt_end(); mark = -1; flash = 1;
        if ((f = fopen("settings", "w"))) { fprintf(f, "%d\n", size); fclose(f); }
        break;
    }
    case K_BACK:
        if (!busy(name, sizeof name - 1)) return 1;
        sprintf(title, " Still running: %s", name);
        asking = LEAVING; panel = question; panel_n = 2;
        break;
    default: send_key(k);
    }
    return 0;
}

/* -------------------------------------------------------------------- main */

static int bytes(int fd, unsigned char *b, int max)
{
    int n = read(fd, b, max);
    return n > 0 ? n : n < 0 && (errno == EAGAIN || errno == EINTR) ? 0 : -1;
}

/* Wait for one key, for messages that end the program. */
static void any_key(void)
{
    int e;
#ifdef SIM
    dump();
#endif
    while (read(kfd, &e, 1) == 1) ;
    do { e = key_wait(-1); } while (e >= 128);
}

static void say(const char *s) { vt_put((const unsigned char *)s, strlen(s)); }

static int run(void)
{
    unsigned char b[4096];
    long dirty_at = 0, quiet_at = 0, key_at = 0, started = now(), inverted_at = 0;
    int inverted = 0, dirty = 1, keys = 0, n, i, wait, ended = 0, status = 0, k;
#ifdef SIM
    int idle = 0;
#endif

    dirty_at = quiet_at = now();
    for (;;) {
        struct pollfd p[2];
        /* how long to sleep */
        wait = 1000;
        if (typing && PAUSE - since(key_at) < wait) wait = PAUSE - since(key_at);
        if (dirty) {
            int a = QUIET - since(quiet_at), c = LONGEST - since(dirty_at);
            wait = a < c ? a : c;
        }
#ifdef SIM
        if (!dirty && idle < 5) wait = 40;
#endif
        p[0].fd = kfd; p[1].fd = pty; p[0].events = p[1].events = POLLIN; p[0].revents = p[1].revents = 0;
        if (wait > 0 && (n = poll(p, 2, wait)) > 0 && !((p[0].revents | p[1].revents) & POLLIN)
                && !(p[1].revents & POLLHUP)) {
            long ts[2] = { 0, 50000000 };       /* error: don't spin */
            syscall(__NR_nanosleep, ts, 0);
        }
        n = bytes(kfd, b, 64);                  /* also without poll, in case it ever misses a key */
#ifdef SIM
        idle = n > 0 || p[1].revents || dirty ? 0 : idle + 1;
        if (idle == 5) dump();
#endif
        for (i = 0; i < n; i++) {
            if (!(k = translate(b[i]))) continue;
            keys++; key_at = now();
            if (press(k)) return 0;
            if (!dirty) { dirty = 1; dirty_at = key_at; }
            quiet_at = key_at;                  /* give the program a moment to answer */
        }
        n = bytes(pty, b, sizeof b);
        if (n > 0) {
            vt_put(b, n);
            if (vt.bell) { vt.bell = 0; beep = 1; start_beep(); }
            if (!dirty) { dirty = 1; dirty_at = now(); }
            quiet_at = now();
        } else if (!ended) {
            /* EIO: nobody has the terminal open any more. A background job can keep it open after the shell. */
            i = waitpid(shell, &status, WNOHANG);
            if (i == shell || (n < 0 && i < 0)) ended = 1;
            else if (n < 0) { long ts[2] = { 0, 50000000 }; syscall(__NR_nanosleep, ts, 0); }    /* don't spin */
        } else {
            if (keys) return 0;                 /* "exit" */
            say("\r\n[The shell ended by itself. Press a key.]");
            printf("shell ended after %ld ms, status 0x%x\n", since(started), status);
            refresh(0);
            any_key();
            return 1;
        }
        if (typing && since(key_at) >= PAUSE) { typing = 0; if (!dirty) refresh(0); }
        if (dirty && (since(quiet_at) >= QUIET || since(dirty_at) >= LONGEST)) {
            int now_inverted = vt_inverted();
            if (now_inverted && !inverted) inverted_at = now();
            inverted = now_inverted;
            if (inverted && since(inverted_at) < FLASH) quiet_at = dirty_at = now();    /* look again soon */
            else { refresh(since(quiet_at) < QUIET); dirty = 0; }
        }
    }
}

int main(int argc, char **argv)
{
    const char *bad;
    FILE *f;
    int s, i, ret;

    setvbuf(stdout, 0, _IOLBF, 0);
    catch_faults();
    if (argc > 1 && !strcmp(argv[1], "--beep")) {       /* only try the sound */
        if ((bad = play_beep())) printf("beep: %s: %s\n", bad, strerror(errno));
        else printf("beep: played\n");
        return bad != 0;
    }
    signal(SIGPIPE, SIG_IGN);
    if (fb_open() || key_open()) return 1;
    kfd = open("/dev/misc/keyboard", O_RDONLY | O_NONBLOCK);    /* same queue as k1key.c, whose handle is private */
    if (kfd < 0) { perror("keyboard"); return 1; }
    if ((f = fopen("settings", "r"))) {
        if (fscanf(f, "%d", &s) == 1 && s >= 0 && s < SIZES) size = s;
        fclose(f);
    }
    use_size(size);
    if (vt_open(columns(), lines())) return 1;
    centre();
    say("Sym: symbols and help.  Back: leave.\r\n");
    bad = start_shell(argc > 1 ? argv[1] : "/", argc > 2 ? argv[2] : "/bin/sh");
    if (bad) {
        char m[120];
        sprintf(m, "\r\nCan't start a shell: %s: %s\r\nPress a key to leave.", bad, strerror(errno));
        printf("%s\n", m);
        say(m); refresh(0); any_key();
        return 1;
    }
    ret = run();
    /* Closing the terminal tells the shell and the program in front to stop. */
    close(pty);
    for (i = 0; i < 20 && waitpid(shell, 0, WNOHANG) == 0; i++) {
        long ts[2] = { 0, 100000000 };
        if (i == 15) kill(shell, SIGKILL);
        syscall(__NR_nanosleep, ts, 0);
    }
    sync();                             /* files written in the shell reach the flash */
    fb_close();
    return ret;
}
