/* PC preview of the ink style: writes every 5th frame of a demo as a PGM.
 * PREVIEW=prefix, FROM/TO = frame range, MENU=1 opens the menu. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "doomgeneric.h"
#include "doomkeys.h"
#include "doomstat.h"
#include "i_system.h"
#include "i_video.h"
#include "ink.h"
static uint32_t now; static int frame;
static void leave(void) { exit(0); }
void DG_Init(void) { I_AtExit(leave, true); }
void DG_SleepMs(uint32_t ms) { now += ms; }
uint32_t DG_GetTicksMs(void) { return now += 1; }
void DG_SetWindowTitle(const char *t) { (void)t; }
static int num(const char *n, int d) { return getenv(n) ? atoi(getenv(n)) : d; }
int DG_GetKey(int *p, unsigned char *k)
{
    const char *keys = getenv("KEYS"); static int i; static int at;
    if (!keys || frame < num("FROM", 0) || !keys[i] || frame < at) return 0;
    *p = !(i & 0) ; *k = keys[i] == 'E' ? KEY_ESCAPE : keys[i] == 'N' ? KEY_ENTER : keys[i] == 'D' ? KEY_DOWNARROW : keys[i] == 'T' ? KEY_TAB : keys[i];
    i++; at = frame + 5; return 1;
}
void DG_DrawFrame(void)
{
    int i, style; FILE *f; char n[300]; unsigned char rgb[256][3], t[256];
    if (frame++ % 5 || frame <= num("FROM", 0) || frame > num("TO", 1 << 30)) return;
    for (i = 0; i < 256; i++) {
        int l, inv, gb = colors[i].g > colors[i].b ? colors[i].g : colors[i].b;
        rgb[i][0] = colors[i].r; rgb[i][1] = colors[i].g; rgb[i][2] = colors[i].b;
        l = (colors[i].r * 77 + colors[i].g * 150 + colors[i].b * 29) >> 8;
        if (colors[i].r > gb) l += (colors[i].r - gb) * 6 / 10;
        inv = 255 - (l > 255 ? 255 : l); t[i] = 255 - inv * inv / 255;
    }
    ink_palette(rgb, t);
    style = menuactive ? STYLE_MENU : automapactive ? STYLE_MAP : STYLE_INK;
    ink_render(style);
    sprintf(n, "%s_%04d.pgm", getenv("PREVIEW"), frame - 1);
    f = fopen(n, "wb"); fprintf(f, "P5\n320 200\n255\n");
    for (i = 0; i < 64000; i++) fputc(ink_out[i] ? 0 : 255, f);
    fclose(f);
}
int main(int c, char **v) { doomgeneric_Create(c, v); for (;;) doomgeneric_Tick(); }
