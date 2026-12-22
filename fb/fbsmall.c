/* fbsmall - do very small updates really appear, and how fast are they?
 * Flips one box per size 6 times, ending black. Any box missing from the final
 * row was reported as updated without reaching the screen.
 * Boxes flip light gray/black, or white/black if run as "fbsmall bw". */
#include <stdio.h>
#include <string.h>
#include <sys/syscall.h>
#include <unistd.h>
#include "k1fb.h"

static long ms_now(void)
{
    long tv[2] = { 0, 0 };
    syscall(__NR_gettimeofday, tv, 0);
    return (tv[0] % 100000) * 1000L + tv[1] / 1000;
}

int main(int argc, char **argv)
{
    int bw = argc > 1 && !strcmp(argv[1], "bw");
    static const int size[] = { 8, 16, 24, 32, 48, 64, 96 };
    int s, f, x = 40;
    char label[8];

    catch_faults();
    if (fb_open() < 0) return 1;
    fb_clear(WHITE);
    fb_text(40, 200, 2, BLACK, "a black box above each number?");
    for (s = 0; s < 7; s++) {
        sprintf(label, "%d", size[s]);
        fb_text(40 + s * 72, 440, 2, BLACK, label);
    }
    if (fb_update(1) < 0) { perror("full update"); return 1; }

    for (s = 0; s < 7; s++, x += 72) {
        printf("%2dx%-2d ms:", size[s], size[s]);
        for (f = 0; f < 6; f++) {
            long t0;
            fb_rect(x, 300, size[s], size[s], f & 1 ? BLACK : bw ? WHITE : LIGHT);
            t0 = ms_now();
            if (fb_update_rect(x, 300, size[s], size[s]) < 0) { perror("update"); return 1; }
            printf(" %4ld", ms_now() - t0);
        }
        printf("\n");
    }
    fb_close();
    return 0;
}
