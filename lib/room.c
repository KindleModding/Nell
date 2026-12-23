/* room - walk around a small maze in first person. Start it with run.sh.
 *   W/S move, A/D turn, AA (font size) = clean full refresh, Back = quit.
 *   ./room dump F.pgm    write the first frame to a file instead
 *
 * Pure black and white, because gray doubles the e-ink update time. */
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/syscall.h>
#include <unistd.h>
#include "k1fb.h"
#include "k1key.h"

#define VIEW_Y  40
#define VIEW_H  400
#define RAYS    300                 /* each ray is 2 pixels wide */
#define MAP_X   172
#define MAP_Y   460
#define CELL    16
#define ONE     65536               /* 16.16 fixed point; there is no FPU */
#define FAR     (256 * ONE)
#define IDLE_MS 120000

static const char *map[12] = {
    "################",
    "#      #       #",
    "#      #       #",
    "#      #   ##  #",
    "#          ##  #",
    "#      #       #",
    "####  ####  ####",
    "#      #       #",
    "#  #           #",
    "#  #   #    #  #",
    "#      #       #",
    "################" };

/* sin(i * 2pi / 64) in 16.16 */
static const int sine[64] = {
    0, 6424, 12785, 19024, 25080, 30893, 36410, 41576,
    46341, 50660, 54491, 57798, 60547, 62714, 64277, 65220,
    65536, 65220, 64277, 62714, 60547, 57798, 54491, 50660,
    46341, 41576, 36410, 30893, 25080, 19024, 12785, 6424,
    0, -6424, -12785, -19024, -25080, -30893, -36410, -41576,
    -46341, -50660, -54491, -57798, -60547, -62714, -64277, -65220,
    -65536, -65220, -64277, -62714, -60547, -57798, -54491, -50660,
    -46341, -41576, -36410, -30893, -25080, -19024, -12785, -6424
};

static int px = 5 * ONE / 2, py = 9 * ONE / 2, angle = 0;

static int sin64(int a) { return sine[a & 63]; }
static int cos64(int a) { return sine[(a + 16) & 63]; }
static int mul(int a, int b) { return (int)((long long)a * b >> 16); }
static int solid(int x, int y)
{
    return x < 0 || y < 0 || x > 15 || y > 11 || map[y][x] == '#';
}

static long ms_now(void)
{
    long tv[2] = { 0, 0 };
    syscall(__NR_gettimeofday, tv, 0);
    return (tv[0] % 100000) * 1000L + tv[1] / 1000;
}

static void nap(int ms)
{
    long ts[2] = { 0, ms * 1000000L };
    syscall(__NR_nanosleep, ts, 0);
}

/* pattern[shade][row]: one byte = 4 dithered pixels; shade 0 white .. 16 black */
static unsigned char pattern[17][4];

static void make_patterns(void)
{
    static const int bayer[4][4] = {
        { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
    int s, y, x;

    for (s = 0; s <= 16; s++)
        for (y = 0; y < 4; y++) {
            pattern[s][y] = 0;
            for (x = 0; x < 4; x++)
                if (bayer[y][x] < s) pattern[s][y] |= 3 << (6 - 2 * x);
        }
}

static int inverse(int v)       /* |1/v|, limited so sums can't overflow */
{
    unsigned a = v < 0 ? -(unsigned)v : (unsigned)v, r;
    if (a < 256) return FAR;
    r = 0xffffffffu / a;
    return r > FAR ? FAR : (int)r;
}

static void draw_view(void)
{
    int dx = cos64(angle), dy = sin64(angle);
    int i, y, last_wall = -1, last_top = 0;

    for (i = 0; i < RAYS; i++) {
        int cam = (2 * i + 1 - RAYS) * (ONE * 3 / 4) / RAYS;
        int rx = dx - mul(dy, cam), ry = dy + mul(dx, cam);
        int cx = px >> 16, cy = py >> 16;
        int ix = inverse(rx), iy = inverse(ry);
        int stepx = rx < 0 ? -1 : 1, stepy = ry < 0 ? -1 : 1;
        int fx = px & 0xffff, fy = py & 0xffff;
        int tx = mul(rx < 0 ? fx : ONE - fx, ix);
        int ty = mul(ry < 0 ? fy : ONE - fy, iy);
        int side, dist, h, top, shade, wall, edge;
        unsigned char mask = i & 1 ? 0x0f : 0xf0;
        unsigned char *p = fb + VIEW_Y * FB_STRIDE + i / 2;

        do {
            if (tx < ty) { dist = tx; tx += ix; cx += stepx; side = 0; }
            else         { dist = ty; ty += iy; cy += stepy; side = 1; }
        } while (!solid(cx, cy));

        if (dist < ONE / 16) dist = ONE / 16;
        h = (int)((unsigned)(VIEW_H * ONE) / (unsigned)dist);
        if (h > VIEW_H) h = VIEW_H;
        top = (VIEW_H - h) / 2;

        shade = 2 + (side ? 5 : 0) + dist / (ONE * 3 / 2);
        if (shade > 12) shade = 12;

        /* Outline: a vertical line where the wall face changes. Neighbouring
         * cells of one flat wall share a face, so they don't get one. */
        wall = side ? 1000 + cy * 2 + (stepy > 0) : cx * 2 + (stepx > 0);
        edge = i && (wall != last_wall || top - last_top > 12 || last_top - top > 12);
        last_wall = wall;
        last_top = top;

        for (y = 0; y < VIEW_H; y++, p += FB_STRIDE) {
            int s;
            if (y < top) s = 0;
            else if (y >= VIEW_H - top) s = 1 + (VIEW_H - y) / 50;
            else if (edge || y < top + 2 || y >= VIEW_H - top - 2) s = 16;
            else s = shade;
            *p = (*p & ~mask) | (pattern[s][y & 3] & mask);
        }
    }
}

static void draw_map(void)
{
    int x, y, i;

    for (y = 0; y < 12; y++)
        for (x = 0; x < 16; x++)
            fb_rect(MAP_X + x * CELL, MAP_Y + y * CELL, CELL, CELL,
                    solid(x, y) ? BLACK : WHITE);
    x = MAP_X + (px >> 12);     /* 16 pixels per cell */
    y = MAP_Y + (py >> 12);
    fb_rect(x - 3, y - 3, 7, 7, BLACK);
    for (i = 0; i < 12; i++)
        fb_rect(x + (cos64(angle) * i >> 16), y + (sin64(angle) * i >> 16), 2, 2, BLACK);
}

static void move(int dist)
{
    int nx = px + mul(cos64(angle), dist), ny = py + mul(sin64(angle), dist);
    int gap = ONE / 5;          /* keep this far from walls; slide along them */

    if (!solid((nx + (nx > px ? gap : -gap)) >> 16, py >> 16)) px = nx;
    if (!solid(px >> 16, (ny + (ny > py ? gap : -gap)) >> 16)) py = ny;
}

static void draw_all(void)
{
    draw_view();
    draw_map();
}

int main(int argc, char **argv)
{
    int dump = argc == 3 && !strcmp(argv[1], "dump");
    int frames = 0, quit = 0;
    long draw_ms = 0, update_ms = 0, last_input;

    catch_faults();
    make_patterns();
    if (dump ? fb_open_offline() : fb_open()) return 1;
    fb_clear(WHITE);
    fb_text(60, 12, 2, BLACK, "The Room, on a Kindle 1");
    fb_text(60, 680, 2, BLACK, "W/S  walk\nA/D  turn\nAA   clean the screen\nBack quit");
    draw_all();
    if (dump) return fb_dump(argv[2]) ? 1 : 0;

    if (key_open() < 0) return 1;
    /* Ctrl-C during an update would cut short the driver's wait for the screen,
     * which may be what jammed it before. Quit with Back instead. */
    signal(SIGINT, SIG_IGN);
    printf("running: press Back on the Kindle to quit (Ctrl-C is disabled)\n");
    if (fb_update(1) < 0) { perror("full update"); return 1; }

    last_input = ms_now();
    while (!quit) {
        int go, turn;
        long t0, t1;

        if (key_poll()) last_input = ms_now();
        go = key_active(KEY_W) - key_active(KEY_S);
        turn = key_active(KEY_D) - key_active(KEY_A);
        quit = key_active(KEY_BACK);
        if (key_active(KEY_FONT)) fb_update(1);
        key_clear();

        if (ms_now() - last_input > IDLE_MS) {
            printf("no keys for %d seconds, quitting\n", IDLE_MS / 1000);
            break;
        }
        if (quit || (!go && !turn)) { nap(20); continue; }

        t0 = ms_now();
        angle = (angle + turn * 4) & 63;
        if (go) move(go * (ONE * 2 / 5));
        draw_all();
        t1 = ms_now();
        if (fb_update_rect(0, VIEW_Y, FB_W, MAP_Y + 12 * CELL - VIEW_Y) < 0) {
            perror("update");
            break;
        }
        draw_ms += t1 - t0;
        update_ms += ms_now() - t1;
        frames++;
    }
    if (frames)
        printf("%d frames: draw %ld ms, update %ld ms on average\n",
               frames, draw_ms / frames, update_ms / frames);
    key_close();
    fb_close();
    return 0;
}
