/* Pretend e-ink driver: keeps what the panel would show, so that anything drawn but never sent
 * to the screen is missing from the pictures too. Saves shots/NNNN.pgm at every update. */
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/syscall.h>
#include <unistd.h>
extern unsigned char *fb;
static unsigned char panel[120000];

int __wrap_ioctl(int fd, unsigned long r, ...)
{
    static int n = -1;
    va_list a; int *p, x, y, i, f, slow = getenv("SIM_SLOW") != 0;
    static unsigned char out[480015];
    static char name[40];

    va_start(a, r); p = va_arg(a, int *); va_end(a);
    if (r == 0x4600) { memset(p, 0, 160); p[0] = 600; p[1] = 800; p[6] = 2; return 0; }
    while (n < 0 || !access(name, F_OK)) sprintf(name, "shots/%04d.pgm", ++n);  /* survives exec */
    if (r == 0x46dd) {
        fprintf(stderr, "U %d part %d %d %d %d\n", n, p[0], p[1], p[2], p[3]);
        if (p[0] % 8 || (p[2] - p[0]) % 8 || p[0] < 0 || p[2] > 600 || p[1] < 0 || p[3] > 800 || p[1] >= p[3] || p[0] >= p[2])
            fprintf(stderr, "BAD RECT\n");
        for (y = p[1]; y < p[3]; y++) memcpy(panel + y * 150 + p[0] / 4, fb + y * 150 + p[0] / 4, (p[2] - p[0]) / 4);
    } else {
        fprintf(stderr, "U %d ioctl %lx full=%ld\n", n, r, (long)p);
        memcpy(panel, fb, sizeof panel);
    }
    i = sprintf((char *)out, "P5\n600 800\n255\n");
    for (x = 0; x < 480000; x++) out[i++] = 255 - 85 * (panel[x >> 2] >> (6 - 2 * (x & 3)) & 3);
    f = open(name, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (write(f, out, i) != i) fprintf(stderr, "cannot save %s\n", name);
    close(f);
    if (slow) { long t[2] = { r != 0x46dd, r == 0x46dd ? 540000000 : 128000000 }; syscall(__NR_nanosleep, t, 0); }
    return 0;
}

#ifdef PC       /* on the PC, find the device files in the test's own folder */
int __real_open(const char *, int, ...);
int __wrap_open(const char *path, int flags, ...)
{
    va_list a; int mode; char s[300];
    va_start(a, flags); mode = va_arg(a, int); va_end(a);
    if (!strncmp(path, "/dev/", 5)) { snprintf(s, sizeof s, "%s%s", getenv("SIM_ROOT"), path); path = s; }
    return __real_open(path, flags, mode);
}
#endif
