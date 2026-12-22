/* fbbench - time partial updates of different sizes, to see what a game could get.
 * Each frame changes every pixel in the area (a checkerboard that flips). */
#include <stdio.h>
#include <sys/syscall.h>
#include <unistd.h>
#include "k1fb.h"

/* Direct syscall: libc's version needs a newer kernel. */
static long ms_now(void)
{
    long tv[2] = { 0, 0 };
    syscall(__NR_gettimeofday, tv, 0);
    return (tv[0] % 100000) * 1000L + tv[1] / 1000;
}

static void checker(int x, int y, int w, int h, int phase)
{
    int i, j;
    for (j = 0; j < h; j += 8)
        for (i = 0; i < w; i += 8)
            fb_rect(x + i, y + j, 8, 8, ((i + j) / 8 + phase) & 1 ? BLACK : WHITE);
}

int main(void)
{
    static const int size[][2] = {
        { 8, 8 }, { 160, 96 }, { 320, 200 }, { 480, 304 }, { 600, 400 }, { 600, 800 } };
    unsigned s;
    int f;

    catch_faults();
    if (fb_open() < 0) return 1;
    fb_clear(WHITE);
    if (fb_update(1) < 0) { perror("full update"); return 1; }

    printf("   size     draw ms   update ms (4 frames)\n");
    for (s = 0; s < sizeof size / sizeof *size; s++) {
        int w = size[s][0], h = size[s][1];
        int x = ((FB_W - w) / 2) & ~7, y = (FB_H - h) / 2;
        long t0, draw = 0, up[4];

        for (f = 0; f < 4; f++) {
            t0 = ms_now();
            checker(x, y, w, h, f);
            draw += ms_now() - t0;
            t0 = ms_now();
            if (fb_update_rect(x, y, w, h) < 0) { perror("update"); return 1; }
            up[f] = ms_now() - t0;
        }
        printf("%3dx%-3d %9ld    %5ld %5ld %5ld %5ld\n",
               w, h, draw / 4, up[0], up[1], up[2], up[3]);
    }
    fb_close();
    return 0;
}
