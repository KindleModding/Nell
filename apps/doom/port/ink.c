/* See ink.h. The hooks at the bottom are called from inside Doom's renderer. */
#include <stdlib.h>
#include <string.h>
#include "doomstat.h"
#include "i_video.h"
#include "r_local.h"
#include "w_wad.h"
#include "ink.h"

#define W 320
#define H 200
#define BAR 168                     /* first row of the status bar */
#define PAPER 251                   /* marks "nothing here" behind menus */

unsigned char ink_out[W * H];
static unsigned char tone[256];     /* palette index -> brightness */
static unsigned char red[256];      /* 1 = bright red (text, numbers), 2 = its dark shading */
static unsigned char scene[W * H];  /* the view before monsters and items */
static unsigned char kind[W * H];   /* what each part of the view is: */
enum { WALL, FLAT, EDGE, LIQUID };
static int have_scene;

void ink_palette(const unsigned char rgb[256][3], const unsigned char *t)
{
    int i;

    memcpy(tone, t, 256);
    for (i = 0; i < 256; i++) {
        int r = rgb[i][0], g = rgb[i][1], b = rgb[i][2], m = g > b ? g : b;
        red[i] = r > 2 * m && r > 24 ? (r > 110 ? 1 : 2) : 0;
    }
}

/* Sum of the (2r+1)x(2r+1) square around every pixel, edges repeated. */
static void box(const unsigned char *in, int rows, int r, unsigned short *out)
{
    static unsigned col[W];
    int x, y, k;

    for (x = 0; x < W; x++) {
        col[x] = in[x] * (r + 1);
        for (k = 1; k <= r; k++) col[x] += in[(k < rows ? k : rows - 1) * W + x];
    }
    for (y = 0; y < rows; y++) {
        unsigned sum = col[0] * (r + 1);
        const unsigned char *add = in + (y + r + 1 < rows ? y + r + 1 : rows - 1) * W;
        const unsigned char *sub = in + (y - r > 0 ? y - r : 0) * W;

        for (k = 1; k <= r; k++) sum += col[k];
        for (x = 0; x < W; x++) {
            *out++ = sum;
            sum += col[x + r + 1 < W ? x + r + 1 : W - 1] - col[x - r > 0 ? x - r : 0];
        }
        for (x = 0; x < W; x++) col[x] += add[x] - sub[x];
    }
}

static void ink_scene(void)
{
    static unsigned char buf[W * BAR], thing[W * BAR];
    static unsigned short near[W * BAR], wide[W * BAR], count[W * BAR], around[W * BAR];
    const unsigned char *now = I_VideoBuffer;
    int i, x, y;

    /* Walls: lines wherever the texture is darker than its surroundings. */
    for (i = 0; i < W * BAR; i++) buf[i] = tone[scene[i]];
    box(buf, BAR, 1, near);                         /* 9 pixels */
    box(buf, BAR, 7, wide);                         /* 225 pixels */
    for (i = 0; i < W * BAR; i++) {
        if (kind[i] == EDGE) ink_out[i] = 1;
        else if (kind[i] == FLAT) ink_out[i] = 0;
        else if (kind[i] == LIQUID) {
            x = i % W; y = i / W;
            ink_out[i] = y % 6 == 0 && (x + y * 5) % 16 < 7;
        } else ink_out[i] = near[i] * 100 + 3600 < wide[i] * 3;     /* < 75% */
    }

    /* Monsters, items, weapon, messages: whatever was drawn over the scene.
     * Dark half solid black, with a white outline to lift it off the walls. */
    for (i = 0; i < W * BAR; i++) {
        thing[i] = now[i] != scene[i];
        buf[i] = thing[i] ? tone[now[i]] : 0;
    }
    box(thing, BAR, 1, near);
    box(thing, BAR, 6, count);
    box(buf, BAR, 6, wide);
    for (i = 0; i < W * BAR; i++) around[i] = count[i];
    for (i = 0; i < W * BAR; i++) {
        if (near[i] >= 4)
            ink_out[i] = red[now[i]] && i < 34 * W ? red[now[i]] == 1 :
                         tone[now[i]] * around[i] < wide[i] * 21 / 20;
        else if (near[i]) ink_out[i] = 0;
    }
}

void ink_render(int style)
{
    const unsigned char *now = I_VideoBuffer;
    int i;

    if (style == STYLE_MENU) {
        for (i = 0; i < W * H; i++) {
            int c = now[i];
            if (c == PAPER) ink_out[i] = 0;
            else if (red[c]) ink_out[i] = red[c] == 1;
            else    /* skull and boxes: dark parts, plus an outline */
                ink_out[i] = tone[c] < 35 || i < W || i >= W * (H - 1) ||
                    now[i - 1] == PAPER || now[i + 1] == PAPER ||
                    now[i - W] == PAPER || now[i + W] == PAPER;
        }
        return;
    }
    if (style == STYLE_MAP) {
        for (i = 0; i < W * BAR; i++) ink_out[i] = red[now[i]] != 2 && tone[now[i]] > 40;
    } else if (have_scene) ink_scene();
    for (i = W * BAR; i < W * H; i++)
        ink_out[i] = red[now[i]] ? red[now[i]] == 1 : tone[now[i]] < 75;
}

/* ---- called from Doom ---- */

/* r_main.c: before the walls */
void DG_SceneBegin(void) { memset(kind, WALL, sizeof kind); }

/* r_plane.c: every floor and ceiling area, as a top and bottom per column */
void DG_ScenePlane(int picnum, int x1, int x2, const byte *top, const byte *bottom)
{
    static int nuke = -2, water;
    int x, y, k, fill, rep, px, lt = -1, lb = -1;

    if (nuke == -2) {
        nuke = W_CheckNumForName("NUKAGE1");
        water = W_CheckNumForName("FWATER1");
        nuke = nuke < 0 ? -1 : nuke - firstflat;
        water = water < 0 ? -1 : water - firstflat;
    }
    fill = (nuke >= 0 && picnum >= nuke && picnum < nuke + 3) ||
           (water >= 0 && picnum >= water && picnum < water + 4) ? LIQUID : FLAT;
    for (x = x1; x <= x2; x++) {
        int t = top[x], b = bottom[x];

        if (t > b || t == 0xff) { lt = lb = -1; continue; }
        for (rep = 0; rep <= detailshift; rep++) {
            px = viewwindowx + (x << detailshift) + rep;
            if (px >= W) break;
            for (y = t; y <= b; y++) {
                /* join steps between columns into one unbroken line */
                k = y == t || y == b ||
                    (lt >= 0 && (y < lt || y > lb)) ? EDGE : fill;
                if (y == 0 || y == viewheight - 1) k = fill;
                if ((y == t || y == b) && t == b) k = EDGE;
                kind[(viewwindowy + y) * W + px] = k;
            }
        }
        lt = t; lb = b;
    }
}

/* r_main.c: after walls and floors, before monsters */
void DG_SceneDrawn(void)
{
    memcpy(scene, I_VideoBuffer, sizeof scene);
    have_scene = 1;
}

/* d_main.c: menus are drawn alone on white. Doom's own picture is put back
 * afterwards, because it only redraws the parts it thinks have changed. */
static unsigned char behind[W * H];
static int hidden;

void DG_BeforeMenu(void)
{
    memcpy(behind, I_VideoBuffer, sizeof behind);
    memset(I_VideoBuffer, PAPER, W * H);
    hidden = 1;
}

void DG_AfterMenu(void)
{
    if (hidden) memcpy(I_VideoBuffer, behind, sizeof behind);
    hidden = 0;
}
