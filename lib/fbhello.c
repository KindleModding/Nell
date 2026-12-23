/* fbhello - first drawing test for the Kindle 1.
 *   ./fbhello              draw the test screen
 *   ./fbhello anim         then slide a box around and time the updates
 *   ./fbhello dump F.pgm   don't touch the screen; write the picture to a file */
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/syscall.h>
#include "k1fb.h"

/* Not libc's gettimeofday(): this uClibc implements it with clock_gettime64,
 * which the device's 2.6.10 kernel doesn't have. Use the original syscall. */
static long ms_now(void)
{
    long tv[2] = { 0, 0 };
    syscall(__NR_gettimeofday, tv, 0);
    return (tv[0] % 100000) * 1000L + tv[1] / 1000;
}

static void step(const char *s) { write(2, s, strlen(s)); }

static void draw(void)
{
    static const char *name[4] = { "WHITE", "LIGHT", "DARK", "BLACK" };
    int i;

    fb_clear(WHITE);

    /* 1px line on the very edge, then a thick border: shows any offset/stride bug */
    fb_rect(0, 0, FB_W, FB_H, BLACK);
    fb_rect(1, 1, FB_W - 2, FB_H - 2, WHITE);
    fb_rect(8, 8, FB_W - 16, FB_H - 16, BLACK);
    fb_rect(12, 12, FB_W - 24, FB_H - 24, WHITE);

    fb_text(60, 50, 6, BLACK, "Hello,\nKindle 1!");
    fb_text(60, 170, 2, DARK, "native code on a 2007 PXA255");

    for (i = 0; i < 4; i++) {
        int x = 60 + i * 120;
        fb_rect(x, 230, 120, 120, BLACK);
        fb_rect(x + 2, 232, 116, 116, i);
        fb_text(x + 20, 360, 2, BLACK, name[i]);
    }

    fb_text(60, 410, 3, BLACK, "ABCDEFGHIJKLM\nNOPQRSTUVWXYZ\n0123456789");
    fb_text(60, 500, 1, BLACK, "scale 1: The quick brown fox jumps over the lazy dog.");
}

static int animate(void)
{
    int step, x = 64, oldx;
    long t0, t, total = 0;

    for (step = 1; step <= 10; step++) {
        oldx = x;
        x += 40;
        fb_rect(oldx, 600, 64, 64, WHITE);
        fb_rect(x, 600, 64, 64, BLACK);
        t0 = ms_now();
        if (fb_update_rect(oldx, 600, x + 64 - oldx, 64) < 0) {
            perror("partial update");
            return 1;
        }
        t = ms_now() - t0;
        total += t;
        printf("partial update %2d: %ld ms\n", step, t);
    }
    printf("average: %ld ms\n", total / 10);
    return 0;
}

int main(int argc, char **argv)
{
    int ret = 0;
    long t0;

    catch_faults();
    if (argc == 2 && !strcmp(argv[1], "crash"))     /* test the crash report */
        *(volatile int *)0x1234 = 1;

    if (argc == 3 && !strcmp(argv[1], "dump")) {
        if (fb_open_offline() < 0) return 1;
        draw();
        ret = fb_dump(argv[2]) ? 1 : 0;
        fb_close();
        return ret;
    }
    if (argc > 2 || (argc == 2 && strcmp(argv[1], "anim"))) {
        fprintf(stderr, "usage: %s [anim | dump FILE.pgm]\n", argv[0]);
        return 2;
    }

    step("[open]");
    if (fb_open() < 0) return 1;
    step("[draw]");
    draw();
    step("[clock]");
    t0 = ms_now();
    step("[update]");
    if (fb_update(1) < 0) {
        perror("full update");
        ret = 1;
    } else {
        printf("full update: %ld ms\n", ms_now() - t0);
        if (argc == 2) ret = animate();
    }
    step("[close]");
    fb_close();
    step("[exit]\n");
    return ret;
}
