/* keytest - print the code of each key pressed, on the console and the screen.
 * /dev/misc/keyboard gives one byte per event (from the stock waitforkey tool).
 * Stops after 40 events; Ctrl-C on the serial console also works. */
#include <errno.h>
#include <fcntl.h>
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
    int kb, n = 0;
    char line[16];
    int quiet = argc > 1;   /* any argument: no screen updates, for exact times */
    long t0;

    catch_faults();
    kb = open("/dev/misc/keyboard", O_RDONLY);
    if (kb < 0) { perror("open /dev/misc/keyboard"); return 1; }
    if (fb_open() < 0) return 1;
    fb_clear(WHITE);
    fb_text(40, 40, 3, BLACK, "Press some keys");
    fb_update(1);
    printf("press keys (40 events, or Ctrl-C to stop)\n");

    t0 = ms_now();
    while (n < 40) {
        unsigned char c = 0;
        int r = read(kb, &c, 1);

        if (r <= 0) {       /* don't spin if the driver returns without a key */
            long ts[2] = { 0, 20000000 };
            if (r < 0 && errno != EINTR && errno != EAGAIN) { perror("read"); break; }
            syscall(__NR_nanosleep, ts, 0);
            continue;
        }
        n++;
        printf("%2d: code %3d (0x%02x) at %ld ms\n", n, c, c, ms_now() - t0);
        fflush(stdout);
        if (quiet) continue;
        sprintf(line, "code %3d", c);
        fb_rect(40, 200, 400, 48, WHITE);
        fb_text(40, 200, 6, BLACK, line);
        fb_update_rect(40, 200, 400, 48);
    }
    fb_close();
    close(kb);
    return 0;
}
