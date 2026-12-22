/* fbprobe - find which step of drawing crashes on the real device.
 * Announces each step before doing it, and reports where a fault happened.
 * If it dies with no "FAULT" line, the kernel killed it (an oops): see dmesg. */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <unistd.h>
#include "k1fb.h"

/* Straight to the terminal: nothing can be lost in a stdio buffer. */
static void say(const char *s) { write(2, s, strlen(s)); }

static void hex(const char *name, unsigned long v)
{
    char b[12];
    int i;
    for (i = 0; i < 8; i++) b[i] = "0123456789abcdef"[(v >> (28 - 4 * i)) & 15];
    b[8] = 0;
    say(name); say("=0x"); say(b);
}

/* libc's sleep() uses a syscall that 2.6.10 lacks. */
static void pause2(void)
{
    long ts[2] = { 2, 0 };
    syscall(__NR_nanosleep, ts, 0);
}

static void result(long r)
{
    if (r < 0) { say("FAILED: "); say(strerror(errno)); say("\n"); }
    else say("ok\n");
}

int main(int argc, char **argv)
{
    unsigned var[40];
    volatile unsigned char *p;
    void *m;
    int fd, i;

    catch_faults();

    if (argc > 1 && !strcmp(argv[1], "crash")) {    /* test the handler itself */
        *(volatile int *)0x1234 = 1;
    }

    say(" 1 open            "); fd = open("/dev/fb/0", O_RDWR); result(fd);
    if (fd < 0) return 1;
    say(" 2 get geometry    "); i = ioctl(fd, 0x4600, var); result(i);
    if (i < 0) return 1;
    hex("   xres", var[0]); hex(" yres", var[1]); hex(" bpp", var[6]); say("\n");
    if (var[0] != FB_W || var[1] != FB_H || var[6] != 2) return 1;

    say(" 3 mmap            ");
    m = mmap(0, FB_SIZE, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_LOCKED, fd, 0);
    result(m == MAP_FAILED ? -1 : 0);
    if (m == MAP_FAILED) return 1;
    hex("   mapped at", (unsigned long)m); say("\n");
    p = m;

    say(" 4 read each page  "); for (i = 0; i < FB_SIZE; i += 4096) (void)p[i]; result(0);
    say(" 5 write each page "); for (i = 0; i < FB_SIZE; i += 4096) p[i] = p[i]; result(0);
    fb = m;
    say(" 6 clear           "); fb_clear(WHITE); result(0);
    say(" 7 rectangle       "); fb_rect(40, 40, 200, 100, BLACK); result(0);
    say(" 8 text            "); fb_text(40, 200, 4, BLACK, "fbprobe"); result(0);
    say(" 9 msync           "); result(msync(m, FB_SIZE, MS_SYNC));
    say("10 update, as eips "); result(ioctl(fd, 0x46DB, 0));
    pause2();
    say("11 full update     "); result(ioctl(fd, 0x46DB, 1));
    pause2();
    say("12 munmap          "); result(munmap(m, FB_SIZE));
    say("13 close           "); result(close(fd));
    say("all steps passed\n");
    return 0;
}
